#include "arena.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static ArenaBlock* arena_find_empty_block(Arena* arena);
static void        arena_reset_blocks(Arena* arena);
static void        arena_merge_next(ArenaBlock* block);
static int         arena_split_block(Arena* arena, ArenaBlock* block, size_t size);
static size_t      arena_round_size(size_t size, size_t limit);

/**
 * @brief Initializes an Arena with a given size.
 *
 * @param size The total size of the arena to allocate.
 * @param maxBlocks The maximum number of blocks that can be allocated at once.
 * @param managed If non-zero, the arena will manage blocks, allowing for freeing and dynamic reallocation.
 * @return A pointer to the initialized Arena structure, or NULL on failure. A managed arena needs
 * maxBlocks to be at least 1.
 */
Arena* arena_init(size_t size, size_t maxBlocks, int managed) {
    Arena* arena;

    if (managed && (maxBlocks == 0 || maxBlocks > SIZE_MAX / sizeof(ArenaBlock))) {
        return NULL;
    }

    if (!(arena = (Arena*) malloc(sizeof(Arena)))) {
        return NULL;
    }

    arena->idx       = 0;
    arena->size      = size;
    arena->maxBlocks = maxBlocks;
    arena->managed   = managed;

    if (!(arena->mem = malloc(size))) {
        free(arena);
        return NULL;
    }

    if (managed) {
        if (!(arena->head = (ArenaBlock*) malloc(sizeof(ArenaBlock) * maxBlocks))) {
            free(arena->mem);
            free(arena);
            return NULL;
        }
        arena_reset_blocks(arena);
    } else {
        arena->head = NULL;
        arena->ptr  = arena->mem;
    }

    return arena;
}

/**
 * @brief Clears the arena.
 *
 * This function clears the arena.
 * - If the arena is managed, it resets all blocks to their initial state.
 * - If the arena is unmanaged, it simply resets the pointer to the start of the memory block.
 *
 * @param arena Pointer to the Arena structure to clear.
 * @return ARENA_SUCCESS.
 */
int arena_clear(Arena* arena) {
    if (arena->managed) {
        arena_reset_blocks(arena);
        return ARENA_SUCCESS;
    }
    arena->ptr = arena->mem;
    return ARENA_SUCCESS;
}

/**
 * @brief Destroys the given Arena, freeing all associated memory.
 *
 * @param arena Pointer to the Arena structure to destroy.
 * @return ARENA_SUCCESS on success.
 */
int arena_destroy(Arena* arena) {
    if (arena->mem) {
        free(arena->mem);
    }

    if (arena->managed) {
        free(arena->head);
    }

    free(arena);
    return ARENA_SUCCESS;
}

/**
 * @brief Dumps the raw memory of the arena to the given file stream.
 *
 * @param arena Pointer to the Arena structure.
 * @param f File stream to write the memory dump to.
 */
void arena_dump(Arena* arena, FILE* f) { fwrite(arena->mem, 1, arena->size, f); }

/**
 * @brief Prints a human-readable representation of the arena's blocks to stdout.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 */
void arena_print(Arena* arena) {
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

/**
 * @brief Free the given block of memory and return the next one
 *
 * Free neighbors are merged into a single block. If the previous block is free, it absorbs the given
 * one, so the given pointer must not be used afterwards.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param block Pointer to the ArenaBlock to free.
 * @return Pointer to the next ArenaBlock after the freed space, or NULL if there is none.
 */
ArenaBlock* arena_free_block(Arena* arena, ArenaBlock* block) {
    if (!arena->managed) {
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

/**
 * @brief Retrieves the ArenaBlock corresponding to the given pointer.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @return Pointer to the corresponding ArenaBlock, or NULL if not found.
 */
ArenaBlock* arena_get_block(Arena* arena, void* p) {
    if (!arena->managed) {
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

/**
 * @brief Allocates a block of memory of the specified size within the arena.
 *
 * This function can only be used if the arena is in managed mode. The block's size is rounded up to a
 * multiple of ARENA_ALIGNMENT, except at the end of an arena that has no room for the padding. If all
 * maxBlocks blocks are in use, only a free block of exactly the rounded size can be allocated.
 *
 * @param arena Pointer to the Arena structure.
 * @param size Size of the memory block to allocate.
 * @return Pointer to the allocated ArenaBlock, or NULL if allocation fails.
 */
ArenaBlock* arena_alloc(Arena* arena, size_t size) {
    if (!arena->managed) {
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

/**
 * @brief Allocates a block of memory of the specified size within the arena.
 *
 * The returned pointer is aligned to ARENA_ALIGNMENT.
 *
 * @param arena Pointer to the Arena structure.
 * @param size Size of the memory block to allocate.
 * @return Pointer to the allocated memory, or NULL if allocation fails.
 */
void* arena_malloc(Arena* arena, size_t size) {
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

    return ARENA_PTR(arena, block);
}

/**
 * @brief Allocates memory for an array of elements, initializing all bytes to zero.
 *
 * @param arena Pointer to the Arena structure.
 * @param num Number of elements to allocate.
 * @param size Size of each element.
 * @return Pointer to the allocated memory, or NULL on failure.
 */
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

/**
 * @brief Reallocates a block of memory to a new size within the arena.
 *
 * If the arena is managed, shrinking happens in place. The block keeps its old size if there is no
 * spare block to track the released memory. If reallocation fails, the existing block is unchanged.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the existing memory block, or NULL to allocate a new one.
 * @param size New size for the memory block.
 * @return Pointer to the reallocated memory, or NULL on failure.
 */
void* arena_realloc(Arena* arena, void* p, size_t size) {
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

    ArenaBlock* block = arena_get_block(arena, p);
    if (!block) {
        // Invalid block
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
        ArenaBlock* newBlock = arena_alloc(arena, size);
        if (!newBlock) {
            return NULL;
        }
        ARENA_COPY(arena, newBlock, block);
        arena_free_block(arena, block);
        return ARENA_PTR(arena, newBlock);
    }
    return NULL;
}

/**
 * @brief Frees a block of memory within the arena.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block to free.
 * @return ARENA_SUCCESS on success, ARENA_FAILURE on failure.
 */
int arena_free(Arena* arena, void* p) {
    if (!arena->managed) {
        return ARENA_FAILURE;
    }

    ArenaBlock* tmp;
    ArenaBlock* block = arena_get_block(arena, p);
    if (!block) {
        // Couldn't find block from pointer
        return ARENA_FAILURE;
    }

    arena_free_block(arena, block);
    return ARENA_SUCCESS;
}

/**
 * @brief Retrieves the tag associated with a memory block.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @return The tag of the block, or ARENA_FAILURE if the block is not found.
 */
int arena_get_tag(Arena* arena, void* p) {
    if (!arena->managed) {
        return ARENA_FAILURE;
    }

    ArenaBlock* block = arena_get_block(arena, p);
    if (block) {
        return block->tag;
    }
    return ARENA_FAILURE;
}

/**
 * @brief Sets the tag for a memory block.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @param tag The tag value to set.
 * @return ARENA_SUCCESS on success, ARENA_FAILURE if the block is not found.
 */
int arena_set_tag(Arena* arena, void* p, int tag) {
    if (!arena->managed) {
        return ARENA_FAILURE;
    }

    ArenaBlock* block = arena_get_block(arena, p);
    if (block) {
        block->tag = tag;
        return ARENA_SUCCESS;
    }

    return ARENA_FAILURE;
}

/**
 * @brief Frees all memory blocks with the specified tag.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to collect.
 */
void arena_collect_tag(Arena* arena, int tag) {
    if (!arena->managed) {
        return;
    }

    ArenaBlock* block;
    while ((block = arena_get_block_by_tag(arena, tag, 0))) {
        arena_free_block(arena, block);
    }
}

/**
 * @brief Retrieves the n-th block with the specified tag.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to search for.
 * @param n The index of the block to retrieve.
 * @return Pointer to the n-th ArenaBlock with the specified tag, or NULL if not found.
 */
ArenaBlock* arena_get_block_by_tag(Arena* arena, int tag, int n) {
    if (!arena->managed) {
        return NULL;
    }

    int count = 0;
    for (size_t i = 0; i < arena->maxBlocks; i++) {
        ArenaBlock* block = &arena->head[i];
        if (block->tag == tag && block->status == ARENA_STATUS_USED) {
            if (count == n) {
                return block;
            }
            count++;
        }
    }

    return NULL;
}

/**
 * @brief Retrieves the pointer to the n-th block with the specified tag.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to search for.
 * @param n The index of the block to retrieve.
 * @return Pointer to the n-th memory block with the specified tag, or NULL if not found.
 */
void* arena_get_ptr_by_tag(Arena* arena, int tag, int n) {
    if (!arena->managed) {
        return NULL;
    }

    ArenaBlock* block = arena_get_block_by_tag(arena, tag, n);
    if (block) {
        return ARENA_PTR(arena, block);
    }
    return NULL;
}

/**
 * @brief Retrieves the version of the arena library.
 *
 * @return String containing the version information.
 */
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
