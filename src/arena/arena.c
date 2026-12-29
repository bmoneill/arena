#include "arena.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static ArenaBlock* arena_find_empty_block(Arena* arena);
static void        arena_reset_blocks(Arena* arena);
static void        arena_merge_next(ArenaBlock* block);
static int         arena_split_block(Arena* arena, ArenaBlock* block, size_t size);
static size_t      arena_round_size(size_t size, size_t limit);
static ArenaBlock* arena_get_used_block(Arena* arena, void* p);

// The public functions are documented in arena.h

Arena* arena_init(size_t size, size_t maxBlocks, int managed) {
    Arena* arena;

    if (managed && (maxBlocks == 0 || maxBlocks > SIZE_MAX / sizeof(ArenaBlock))) {
        return NULL;
    }

    if (!(arena = (Arena*) malloc(sizeof(Arena)))) {
        return NULL;
    }

    arena->size      = size;
    arena->maxBlocks = maxBlocks;
    arena->managed   = managed;

    if (!(arena->mem = malloc(size))) {
        free(arena);
        return NULL;
    }
    arena->ptr = arena->mem;

    if (managed) {
        if (!(arena->head = (ArenaBlock*) malloc(sizeof(ArenaBlock) * maxBlocks))) {
            free(arena->mem);
            free(arena);
            return NULL;
        }
        arena_reset_blocks(arena);
    } else {
        arena->head = NULL;
    }

    return arena;
}

int arena_clear(Arena* arena) {
    if (!arena) {
        return ARENA_FAILURE;
    }

    if (arena->managed) {
        arena_reset_blocks(arena);
        return ARENA_SUCCESS;
    }
    arena->ptr = arena->mem;
    return ARENA_SUCCESS;
}

int arena_destroy(Arena* arena) {
    if (!arena) {
        return ARENA_SUCCESS;
    }

    if (arena->mem) {
        free(arena->mem);
    }

    if (arena->managed) {
        free(arena->head);
    }

    free(arena);
    return ARENA_SUCCESS;
}

int arena_dump(Arena* arena, FILE* f) {
    if (!arena || !f || fwrite(arena->mem, 1, arena->size, f) != arena->size) {
        return ARENA_FAILURE;
    }
    return ARENA_SUCCESS;
}

void arena_print(Arena* arena) {
    if (!arena) {
        return;
    }

    if (!arena->managed) {
        printf("Error: Arena is not managed.\n");
        return;
    }

    printf("Arena Blocks:\n");
    printf("Idx\tSize\tStatus\tTag\n");
    printf("-------------------------------\n");

    ArenaBlock* current = arena->head;
    while (current) {
        const char* statusStr;
        switch (current->status) {
        case ARENA_STATUS_FREE:
            statusStr = "FREE";
            break;
        case ARENA_STATUS_USED:
            statusStr = "USED";
            break;
        case ARENA_STATUS_UNDEFINED:
            statusStr = "UNDEF";
            break;
        default:
            statusStr = "UNKNOWN";
            break;
        }
        printf("%zu\t%zu\t%s\t%d\n", current->idx, current->size, statusStr, current->tag);
        current = current->next;
    }
}

ArenaBlock* arena_free_block(Arena* arena, ArenaBlock* block) {
    if (!arena || !block || !arena->managed || block->status == ARENA_STATUS_UNDEFINED) {
        return NULL;
    }

    block->status = ARENA_STATUS_FREE;
    block->tag    = ARENA_TAG_NONE;

    if (block->next && block->next->status == ARENA_STATUS_FREE) {
        arena_merge_next(block);
    }

    // Merge into the previous block, not the other way around, so that the head block stays the head.
    if (block->prev && block->prev->status == ARENA_STATUS_FREE) {
        block = block->prev;
        arena_merge_next(block);
    }

    return block->next;
}

ArenaBlock* arena_get_block(Arena* arena, void* p) {
    if (!arena || !p || !arena->managed) {
        return NULL;
    }

    ArenaBlock* current = arena->head;
    size_t      idx     = (size_t) ((char*) p - (char*) arena->mem);

    while (current) {
        if (current->idx == idx) {
            return current;
        }
        current = current->next;
    }

    return NULL;
}

ArenaBlock* arena_alloc(Arena* arena, size_t size) {
    if (!arena || !arena->managed || size == 0) {
        return NULL;
    }

    ArenaBlock* current = arena->head;
    while (current) {
        if (current->status == ARENA_STATUS_FREE && current->size >= size
            && (current->size <= arena_round_size(size, current->size)
                || arena_split_block(arena, current, arena_round_size(size, current->size)))) {
            current->status = ARENA_STATUS_USED;
            return current;
        }
        current = current->next;
    }

    return NULL;
}

void* arena_malloc(Arena* arena, size_t size) {
    // An empty allocation would share its address with the next one
    if (!arena || size == 0) {
        return NULL;
    }

    if (!arena->managed) {
        void*  oldHead = arena->ptr;
        size_t oldSize = (size_t) (arena->ptr) - (size_t) (arena->mem);
        if (size > arena->size - oldSize) {
            return NULL;
        }
        arena->ptr = (char*) arena->ptr + arena_round_size(size, arena->size - oldSize);
        return oldHead;
    }

    ArenaBlock* block = arena_alloc(arena, size);
    if (!block) {
        return NULL;
    }

    return arena_block_ptr(arena, block);
}

void* arena_calloc(Arena* arena, size_t num, size_t size) {
    if (size != 0 && num > SIZE_MAX / size) {
        return NULL;
    }

    void* result = arena_malloc(arena, num * size);
    if (result == NULL) {
        return NULL;
    }
    memset(result, 0, num * size);
    return result;
}

void* arena_realloc(Arena* arena, void* p, size_t size) {
    if (!arena || size == 0) {
        return NULL;
    }

    if (!p) {
        return arena_malloc(arena, size);
    }

    if (!arena->managed) {
        // Block sizes are not tracked, but the old block cannot extend past the used memory.
        size_t oldSize = (size_t) ((char*) arena->ptr - (char*) p);
        void*  newP    = arena_malloc(arena, size);
        if (newP != NULL) {
            memcpy(newP, p, oldSize < size ? oldSize : size);
        }
        return newP;
    }

    ArenaBlock* block = arena_get_used_block(arena, p);
    if (!block) {
        // Invalid or freed block
        return NULL;
    }

    if (size <= block->size) {
        // New size not larger than old size
        size = arena_round_size(size, block->size);
        if (size == block->size) {
            // Nothing to release
            return p;
        }

        if (block->next && block->next->status == ARENA_STATUS_FREE) {
            // Expand next block
            size_t delta = block->size - size;
            block->size  = size;
            block->next->idx -= delta;
            block->next->size += delta;
        } else {
            arena_split_block(arena, block, size);
        }

        return p;
    } else {
        // New size greater than old size
        if (block->next && block->next->status == ARENA_STATUS_FREE
            && block->next->size >= size - block->size) {
            // Grow into the next block
            size = arena_round_size(size, block->size + block->next->size);
            arena_merge_next(block);
            if (size < block->size) {
                // Cannot fail, since merging released a spare block
                arena_split_block(arena, block, size);
            }
            return p;
        }

        ArenaBlock* newBlock = arena_alloc(arena, size);
        if (!newBlock) {
            return NULL;
        }
        arena_block_copy(arena, newBlock, block);
        newBlock->tag = block->tag;
        arena_free_block(arena, block);
        return arena_block_ptr(arena, newBlock);
    }
}

int arena_free(Arena* arena, void* p) {
    if (!arena || !arena->managed) {
        return ARENA_FAILURE;
    }

    ArenaBlock* block = arena_get_used_block(arena, p);
    if (!block) {
        // Couldn't find a used block from pointer
        return ARENA_FAILURE;
    }

    arena_free_block(arena, block);
    return ARENA_SUCCESS;
}

int arena_get_tag(Arena* arena, void* p) {
    if (!arena || !arena->managed) {
        return ARENA_FAILURE;
    }

    ArenaBlock* block = arena_get_used_block(arena, p);
    if (block) {
        return block->tag;
    }
    return ARENA_FAILURE;
}

int arena_set_tag(Arena* arena, void* p, int tag) {
    // ARENA_FAILURE is what arena_get_tag() returns when there is no block
    if (!arena || !arena->managed || tag == ARENA_FAILURE) {
        return ARENA_FAILURE;
    }

    ArenaBlock* block = arena_get_used_block(arena, p);
    if (block) {
        block->tag = tag;
        return ARENA_SUCCESS;
    }

    return ARENA_FAILURE;
}

void arena_collect_tag(Arena* arena, int tag) {
    if (!arena || !arena->managed || tag == ARENA_TAG_NONE) {
        return;
    }

    ArenaBlock* block;
    while ((block = arena_get_block_by_tag(arena, tag, 0))) {
        arena_free_block(arena, block);
    }
}

ArenaBlock* arena_get_block_by_tag(Arena* arena, int tag, int n) {
    if (!arena || !arena->managed) {
        return NULL;
    }

    int count = 0;
    // The list is in memory order, unlike the block array
    for (ArenaBlock* block = arena->head; block; block = block->next) {
        if (block->tag == tag && block->status == ARENA_STATUS_USED) {
            if (count == n) {
                return block;
            }
            count++;
        }
    }

    return NULL;
}

void* arena_get_ptr_by_tag(Arena* arena, int tag, int n) {
    if (!arena || !arena->managed) {
        return NULL;
    }

    ArenaBlock* block = arena_get_block_by_tag(arena, tag, n);
    if (block) {
        return arena_block_ptr(arena, block);
    }
    return NULL;
}

const char* arena_version(void) { return ARENA_VERSION; }

/**
 * @brief Rounds a size up to a multiple of ARENA_ALIGNMENT, without exceeding a limit.
 *
 * @param size The size to round up. It must not exceed the limit.
 * @param limit The largest value to return.
 * @return The rounded size, or the limit if there is no room for the padding.
 */
static size_t arena_round_size(size_t size, size_t limit) {
    size_t padding = (ARENA_ALIGNMENT - size % ARENA_ALIGNMENT) % ARENA_ALIGNMENT;
    return padding > limit - size ? limit : size + padding;
}

/**
 * @brief Retrieves the block that starts at the given pointer, only if it is in use.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @return Pointer to the used ArenaBlock, or NULL if there is none.
 */
static ArenaBlock* arena_get_used_block(Arena* arena, void* p) {
    ArenaBlock* block = arena_get_block(arena, p);
    return block && block->status == ARENA_STATUS_USED ? block : NULL;
}

/**
 * @brief Finds an empty (undefined) block in the arena's block array.
 *
 * This function is used internally to manage block allocations.
 * It can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @return Pointer to an empty ArenaBlock, or NULL if none are available.
 */
static ArenaBlock* arena_find_empty_block(Arena* arena) {
    if (!arena->managed) {
        return NULL;
    }

    ArenaBlock* current = arena->head;

    for (size_t i = 0; i < arena->maxBlocks; i++) {
        if (current->status == ARENA_STATUS_UNDEFINED) {
            return current;
        }
        current++;
    }
    return NULL;
}

/**
 * @brief Resets the block array to a single free block that covers the whole arena.
 *
 * Only free and used blocks are linked into the list, ordered by index. Undefined blocks are spare
 * entries of the array and are never linked. The first entry of the array is always the list's head.
 *
 * @param arena Pointer to the Arena structure. It must be in managed mode.
 */
static void arena_reset_blocks(Arena* arena) {
    for (size_t i = 0; i < arena->maxBlocks; i++) {
        arena->head[i].idx    = -1;
        arena->head[i].size   = 0;
        arena->head[i].tag    = ARENA_TAG_NONE;
        arena->head[i].status = ARENA_STATUS_UNDEFINED;
        arena->head[i].next   = NULL;
        arena->head[i].prev   = NULL;
    }
    arena->head[0].idx    = 0;
    arena->head[0].size   = arena->size;
    arena->head[0].status = ARENA_STATUS_FREE;
}

/**
 * @brief Merges the next block into the given one and makes the next block's entry available again.
 *
 * @param block Pointer to the ArenaBlock to extend. It must have a next block.
 */
static void arena_merge_next(ArenaBlock* block) {
    ArenaBlock* next = block->next;

    block->size += next->size;
    block->next = next->next;
    if (block->next) {
        block->next->prev = block;
    }

    next->idx    = -1;
    next->size   = 0;
    next->tag    = ARENA_TAG_NONE;
    next->status = ARENA_STATUS_UNDEFINED;
    next->next   = NULL;
    next->prev   = NULL;
}

/**
 * @brief Shortens a block and links a new free block for the remaining memory after it.
 *
 * @param arena Pointer to the Arena structure. It must be in managed mode.
 * @param block Pointer to the ArenaBlock to split.
 * @param size New size of the block. It must be smaller than the current size.
 * @return Non-zero on success, or 0 if no block is available, in which case nothing changes.
 */
static int arena_split_block(Arena* arena, ArenaBlock* block, size_t size) {
    ArenaBlock* rest = arena_find_empty_block(arena);
    if (!rest) {
        return 0;
    }

    rest->idx    = block->idx + size;
    rest->size   = block->size - size;
    rest->tag    = ARENA_TAG_NONE;
    rest->status = ARENA_STATUS_FREE;
    rest->prev   = block;
    rest->next   = block->next;
    if (rest->next) {
        rest->next->prev = rest;
    }

    block->size = size;
    block->next = rest;
    return 1;
}
