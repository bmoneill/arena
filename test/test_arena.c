#include "arena/arena.h"
#include "unity.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define INIT_MANAGED(s, b) arena = arena_init(s, b, 1)
#define INIT_UNMANAGED(s)  arena = arena_init(s, 0, 0)

/* Scratch file for tests that write to a stream */
#define OUTPUT_FILE "test_arena_output.tmp"

/* The POSIX names may be hidden on Windows in strict C99 mode */
#ifdef _WIN32
#define FD_CLOSE(fd)     _close(fd)
#define FD_DUP(fd)       _dup(fd)
#define FD_DUP2(src, fd) _dup2(src, fd)
#define FD_OF(stream)    _fileno(stream)
#else
#define FD_CLOSE(fd)     close(fd)
#define FD_DUP(fd)       dup(fd)
#define FD_DUP2(src, fd) dup2(src, fd)
#define FD_OF(stream)    fileno(stream)
#endif

Arena* arena;

void   setUp(void) {}

void   tearDown(void) {
    if (arena) {
        arena_destroy(arena);
        arena = NULL;
    }
}

void test_arena_init_and_destroy_managed(void) {
    size_t arena_size = 1024;
    size_t max_blocks = 10;

    INIT_MANAGED(1024, 10);
    TEST_ASSERT_NOT_NULL(arena);
    TEST_ASSERT_EQUAL(arena_size, arena->size);
    TEST_ASSERT_EQUAL(max_blocks, arena->maxBlocks);
    TEST_ASSERT_EQUAL(1, arena->managed);
    TEST_ASSERT_NOT_NULL(arena->mem);
    TEST_ASSERT_NOT_NULL(arena->head);

    int result = arena_destroy(arena);
    arena      = NULL;
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, result);
}

void test_arena_init_and_destroy_unmanaged(void) {
    size_t arena_size = 2048;

    INIT_UNMANAGED(arena_size);
    TEST_ASSERT_NOT_NULL(arena);
    TEST_ASSERT_EQUAL(arena_size, arena->size);
    TEST_ASSERT_EQUAL(0, arena->managed);
    TEST_ASSERT_NOT_NULL(arena->mem);
    TEST_ASSERT_NOT_NULL(arena->ptr);

    int result = arena_destroy(arena);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, result);
    arena = NULL;
}

void test_arena_alloc_managed(void) {
    size_t size = 128;
    INIT_MANAGED(1024, 10);
    ArenaBlock* block = arena_alloc(arena, size);
    TEST_ASSERT_NOT_NULL(block);
    TEST_ASSERT_EQUAL(0, block->idx);
    TEST_ASSERT_EQUAL(size, block->size);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block->status);
    TEST_ASSERT_EQUAL(ARENA_TAG_NONE, block->tag);
}

void test_arena_alloc_unmanaged(void) {
    INIT_UNMANAGED(1024);
    void* ptr = arena_alloc(arena, 128);
    TEST_ASSERT_NULL(ptr);
}

void test_arena_malloc_managed(void) {
    INIT_MANAGED(1024, 10);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    memset(ptr, 0xAA, 128);
    for (size_t i = 0; i < 128; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xAA, ((uint8_t*) ptr)[i]);
    }

    void* ptr2 = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    memset(ptr2, 0xBB, 128);
    for (size_t i = 0; i < 128; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xBB, ((uint8_t*) ptr2)[i]);
    }

    ArenaBlock* block  = arena_get_block(arena, ptr);
    ArenaBlock* block2 = arena_get_block(arena, ptr2);
    TEST_ASSERT_NOT_NULL(block);
    TEST_ASSERT_NOT_NULL(block2);
    TEST_ASSERT_EQUAL(block, block2->prev);
    TEST_ASSERT_EQUAL(block2, block->next);
    TEST_ASSERT_NULL(block->prev);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, block2->next->status);
}

void test_arena_malloc_unmanaged(void) {
    INIT_UNMANAGED(1024);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    memset(ptr, 0xBB, 128);
    for (size_t i = 0; i < 128; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xBB, ((uint8_t*) ptr)[i]);
    }
}

void test_arena_malloc_unmanaged_size_too_big(void) {
    INIT_UNMANAGED(1024);
    void* ptr  = arena_malloc(arena, 128);
    void* ptr2 = arena_malloc(arena, 1024);
    TEST_ASSERT_NOT_NULL(ptr);
    TEST_ASSERT_NULL(ptr2);
}

void test_arena_calloc_managed(void) {
    size_t n    = 10;
    size_t size = 16;
    INIT_MANAGED(1024, 10);
    void* ptr = arena_calloc(arena, n, size);
    TEST_ASSERT_NOT_NULL(ptr);
    for (size_t i = 0; i < n * size; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x00, ((uint8_t*) ptr)[i]);
    }
}

void test_arena_calloc_unmanaged(void) {
    size_t n    = 10;
    size_t size = 16;
    INIT_UNMANAGED(1024);
    void* ptr = arena_calloc(arena, n, size);
    TEST_ASSERT_NOT_NULL(ptr);
    for (size_t i = 0; i < n * size; i++) {
        TEST_ASSERT_EQUAL_HEX8(0x00, ((uint8_t*) ptr)[i]);
    }
}

void test_arena_calloc_unmanaged_size_too_big(void) {
    INIT_UNMANAGED(1024);
    void* ptr  = arena_calloc(arena, 128, 1);
    void* ptr2 = arena_calloc(arena, 1024, 1);
    TEST_ASSERT_NOT_NULL(ptr);
    TEST_ASSERT_NULL(ptr2);
}

void test_arena_realloc_managed_greater(void) {
    INIT_MANAGED(1024, 10);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    memset(ptr, 0xCC, 128);
    for (size_t i = 0; i < 128; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xCC, ((uint8_t*) ptr)[i]);
    }
    void* new_ptr = arena_realloc(arena, ptr, 256);
    TEST_ASSERT_NOT_NULL(new_ptr);
    for (size_t i = 0; i < 128; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xCC, ((uint8_t*) new_ptr)[i]);
    }
    memset(new_ptr, 0xDD, 256);
    for (size_t i = 0; i < 256; i++) {
        TEST_ASSERT_EQUAL_HEX8(0xDD, ((uint8_t*) new_ptr)[i]);
    }
}

void test_arena_realloc_unmanaged(void) {
    INIT_UNMANAGED(1024);
    void* ptr          = arena_malloc(arena, 128);
    void* reallocedPtr = arena_realloc(arena, ptr, 256);
    TEST_ASSERT_NOT_NULL(reallocedPtr);
    TEST_ASSERT_NOT_EQUAL(ptr, reallocedPtr);
}

void test_arena_realloc_unmanaged_size_too_big(void) {
    INIT_UNMANAGED(256);
    void* ptr          = arena_malloc(arena, 128);
    void* reallocedPtr = arena_realloc(arena, ptr, 256);
    TEST_ASSERT_NULL(reallocedPtr);
}

void test_arena_free_block_managed(void) {
    INIT_MANAGED(1024, 10);
    ArenaBlock* block1 = arena_alloc(arena, 128);
    ArenaBlock* block2 = arena_alloc(arena, 256);
    TEST_ASSERT_NOT_NULL(block1);
    TEST_ASSERT_NOT_NULL(block2);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block1->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);

    arena_free_block(arena, block1);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, block1->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, block2->next->status);
}

void test_arena_get_block(void) {
    INIT_MANAGED(1024, 10);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    ArenaBlock* block = arena_get_block(arena, ptr);
    TEST_ASSERT_NOT_NULL(block);
    TEST_ASSERT_EQUAL(0, block->idx);
    TEST_ASSERT_EQUAL(128, block->size);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block->status);
}

void test_arena_get_block_invalid(void) {
    INIT_MANAGED(1024, 10);
    void*       ptr   = (uint8_t*) arena->mem + 2048; // Out of bounds
    ArenaBlock* block = arena_get_block(arena, ptr);
    TEST_ASSERT_NULL(block);
}

void test_arena_get_block_unmanaged(void) {
    INIT_UNMANAGED(1024);
    void*       ptr   = arena_malloc(arena, 128);
    ArenaBlock* block = arena_get_block(arena, ptr);
    TEST_ASSERT_NULL(block);
}

void test_arena_get_block_by_tag(void) {
    int tag = 42;
    INIT_MANAGED(1024, 10);
    ArenaBlock* block1          = arena_alloc(arena, 128);
    ArenaBlock* block2          = arena_alloc(arena, 256);
    block1->tag                 = tag;
    block2->tag                 = tag;

    ArenaBlock* found_block1    = arena_get_block_by_tag(arena, tag, 0);
    ArenaBlock* found_block2    = arena_get_block_by_tag(arena, tag, 1);
    ArenaBlock* not_found_block = arena_get_block_by_tag(arena, tag, 2);

    TEST_ASSERT_EQUAL(block1, found_block1);
    TEST_ASSERT_EQUAL(block2, found_block2);
    TEST_ASSERT_NULL(not_found_block);
}

void test_arena_set_tag(void) {
    int tag = 99;
    INIT_MANAGED(1024, 10);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    int result = arena_set_tag(arena, ptr, tag);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, result);
    ArenaBlock* block = arena_get_block(arena, ptr);
    TEST_ASSERT_NOT_NULL(block);
    TEST_ASSERT_EQUAL(tag, block->tag);
}

void test_arena_get_tag(void) {
    int tag = 77;
    INIT_MANAGED(1024, 10);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    ArenaBlock* block = arena_get_block(arena, ptr);
    TEST_ASSERT_NOT_NULL(block);
    block->tag        = tag;

    int retrieved_tag = arena_get_tag(arena, ptr);
    TEST_ASSERT_EQUAL(tag, retrieved_tag);
}

void test_arena_collect_tag(void) {
    int tag = 55;
    INIT_MANAGED(1024, 10);
    ArenaBlock* block1 = arena_alloc(arena, 128);
    ArenaBlock* block2 = arena_alloc(arena, 256);
    ArenaBlock* block3 = arena_alloc(arena, 256);
    block1->tag        = tag;
    block2->tag        = 0;
    block3->tag        = tag;

    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block1->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block3->status);
    arena_collect_tag(arena, tag);

    TEST_ASSERT_NOT_EQUAL(ARENA_STATUS_USED, block1->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);
    TEST_ASSERT_NOT_EQUAL(ARENA_STATUS_USED, block3->status);
}

void test_arena_clear_managed(void) {
    INIT_MANAGED(1024, 10);
    ArenaBlock* block1 = arena_alloc(arena, 128);
    ArenaBlock* block2 = arena_alloc(arena, 256);
    TEST_ASSERT_NOT_NULL(block1);
    TEST_ASSERT_NOT_NULL(block2);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block1->status);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, block2->status);

    int result = arena_clear(arena);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, result);

    TEST_ASSERT_EQUAL(0, arena->head[0].idx);
    TEST_ASSERT_EQUAL(arena->size, arena->head[0].size);
    TEST_ASSERT_EQUAL(ARENA_TAG_NONE, arena->head[0].tag);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, arena->head[0].status);

    for (size_t i = 1; i < arena->maxBlocks; i++) {
        TEST_ASSERT_EQUAL(-1, arena->head[i].idx);
        TEST_ASSERT_EQUAL(0, arena->head[i].size);
        TEST_ASSERT_EQUAL(ARENA_TAG_NONE, arena->head[i].tag);
        TEST_ASSERT_EQUAL(ARENA_STATUS_UNDEFINED, arena->head[i].status);
    }
}

void test_arena_clear_unmanaged(void) {
    INIT_UNMANAGED(1024);
    void* ptr = arena_malloc(arena, 128);
    TEST_ASSERT_NOT_NULL(ptr);
    TEST_ASSERT_EQUAL((char*) arena->mem + 128, arena->ptr);

    int result = arena_clear(arena);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, result);
    TEST_ASSERT_EQUAL(arena->mem, arena->ptr);
}

/**
 * @brief Asserts that the block list of a managed arena is consistent.
 *
 * Walks the list from the head and checks that it ends, that the links agree in both directions,
 * that the blocks cover the whole arena without gaps, and that free neighbors have been merged.
 */
static void assert_block_list_valid(void) {
    ArenaBlock* prev   = NULL;
    size_t      count  = 0;
    size_t      offset = 0;

    for (ArenaBlock* block = arena->head; block; block = block->next) {
        TEST_ASSERT_TRUE_MESSAGE(count++ < arena->maxBlocks, "block list has a cycle");
        TEST_ASSERT_EQUAL_PTR(prev, block->prev);
        TEST_ASSERT_NOT_EQUAL(ARENA_STATUS_UNDEFINED, block->status);
        TEST_ASSERT_EQUAL(offset, block->idx);
        if (prev && prev->status == ARENA_STATUS_FREE) {
            TEST_ASSERT_NOT_EQUAL(ARENA_STATUS_FREE, block->status);
        }
        offset += block->size;
        prev = block;
    }
    TEST_ASSERT_EQUAL(arena->size, offset);
}

/** @brief Freeing a block after the head block was freed must merge into the head. */
void test_arena_free_merges_into_head(void) {
    INIT_MANAGED(1024, 16);
    void* x = arena_malloc(arena, 16);
    void* y = arena_malloc(arena, 16);
    void* z = arena_malloc(arena, 16);

    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, x));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, y));
    assert_block_list_valid();
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, arena->head->status);
    TEST_ASSERT_EQUAL(32, arena->head->size);

    // The merged block is reachable and reusable
    TEST_ASSERT_EQUAL_PTR(x, arena_malloc(arena, 32));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, z));
    assert_block_list_valid();
}

/** @brief Freeing a block between two free blocks merges all three and releases both nodes. */
void test_arena_free_merges_both_neighbors(void) {
    INIT_MANAGED(64, 4);
    for (int i = 0; i < 8; i++) {
        void* a = arena_malloc(arena, 16);
        void* b = arena_malloc(arena, 16);
        void* c = arena_malloc(arena, 16);
        TEST_ASSERT_NOT_NULL(c);

        arena_free(arena, a);
        arena_free(arena, c);
        arena_free(arena, b);
        assert_block_list_valid();
        TEST_ASSERT_EQUAL(64, arena->head->size);
    }
}

/** @brief Freeing the last block of a full arena must not touch a missing next block. */
void test_arena_free_last_block(void) {
    INIT_MANAGED(64, 2);
    void* a = arena_malloc(arena, 32);
    void* b = arena_malloc(arena, 32);

    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, b));
    assert_block_list_valid();
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, a));
    assert_block_list_valid();
    TEST_ASSERT_EQUAL(64, arena->head->size);
}

/** @brief arena_free_block() returns the block after the freed space, also after merging. */
void test_arena_free_block_returns_next(void) {
    INIT_MANAGED(1024, 16);
    ArenaBlock* a = arena_alloc(arena, 16);
    ArenaBlock* b = arena_alloc(arena, 16);
    ArenaBlock* c = arena_alloc(arena, 16);

    TEST_ASSERT_EQUAL_PTR(b, arena_free_block(arena, a));
    TEST_ASSERT_EQUAL_PTR(c, arena_free_block(arena, b));
    TEST_ASSERT_NULL(arena_free_block(arena, c));
}

/** @brief A request that does not fit must fail instead of walking the list forever. */
void test_arena_malloc_managed_size_too_big(void) {
    INIT_MANAGED(1024, 16);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));
    assert_block_list_valid();
    TEST_ASSERT_NULL(arena_malloc(arena, 4096));
}

/** @brief Splitting a freed block ahead of used ones must not link a node into the list twice. */
void test_arena_malloc_splits_block_in_the_middle(void) {
    INIT_MANAGED(1024, 16);
    void* a = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));

    arena_free(arena, a);
    TEST_ASSERT_EQUAL_PTR(a, arena_malloc(arena, 16));
    assert_block_list_valid();
    TEST_ASSERT_NULL(arena_malloc(arena, 4096));
}

/** @brief When every block is in use, only exact fits succeed and anything else returns NULL. */
void test_arena_malloc_out_of_blocks(void) {
    INIT_MANAGED(1024, 3);
    void* a = arena_malloc(arena, 32);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));

    TEST_ASSERT_NULL(arena_malloc(arena, 16));
    assert_block_list_valid();

    arena_free(arena, a);
    TEST_ASSERT_NULL(arena_malloc(arena, 16));
    TEST_ASSERT_EQUAL_PTR(a, arena_malloc(arena, 32));
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 1024 - 48));
    assert_block_list_valid();
}

/** @brief Clearing restores a usable list even after it was reordered. */
void test_arena_clear_rebuilds_list(void) {
    INIT_MANAGED(1024, 8);
    void* a = arena_malloc(arena, 64);
    void* b = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 64));
    arena_free(arena, a);
    arena_free(arena, b);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));

    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_clear(arena));
    assert_block_list_valid();
    for (int i = 0; i < 7; i++) {
        TEST_ASSERT_EQUAL_PTR((char*) arena->mem + i * 16, arena_malloc(arena, 16));
        assert_block_list_valid();
    }
}

/** @brief Growing moves the content to a new block and frees the old one. */
void test_arena_realloc_managed_grow_keeps_list(void) {
    INIT_MANAGED(1024, 16);
    char* a = arena_malloc(arena, 16);
    char* b = arena_malloc(arena, 16);
    memset(a, 0xAA, 16);
    memset(b, 0xBB, 16);

    char* grown = arena_realloc(arena, a, 64);
    TEST_ASSERT_NOT_NULL(grown);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, grown, 16);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xBB, b, 16);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, arena_get_block(arena, a)->status);
    assert_block_list_valid();
}

/** @brief Growing past the free space fails and leaves the original block alone. */
void test_arena_realloc_managed_size_too_big(void) {
    INIT_MANAGED(1024, 16);
    char* a = arena_malloc(arena, 16);
    memset(a, 0xAA, 16);

    TEST_ASSERT_NULL(arena_realloc(arena, a, 4096));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, a, 16);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, arena_get_block(arena, a)->status);
    assert_block_list_valid();
}

/** @brief Shrinking gives the tail back, whatever follows the block. */
void test_arena_realloc_managed_shrink(void) {
    INIT_MANAGED(128, 8);
    void* a = arena_malloc(arena, 64);

    // Followed by a free block
    TEST_ASSERT_EQUAL_PTR(a, arena_realloc(arena, a, 48));
    assert_block_list_valid();

    // Followed by a used block: the new node must come from the arena's own array
    void* b = arena_malloc(arena, 80);
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_EQUAL_PTR(a, arena_realloc(arena, a, 16));
    assert_block_list_valid();
    ArenaBlock* tail = arena_get_block(arena, a)->next;
    TEST_ASSERT_TRUE(tail > arena->head && tail < arena->head + arena->maxBlocks);

    // Last block in the arena
    TEST_ASSERT_EQUAL_PTR(b, arena_realloc(arena, b, 16));
    assert_block_list_valid();
}

/** @brief Shrinking without a spare block to track the tail keeps the block at its old size. */
void test_arena_realloc_managed_shrink_out_of_blocks(void) {
    INIT_MANAGED(128, 2);
    void* a = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 64));

    TEST_ASSERT_EQUAL_PTR(a, arena_realloc(arena, a, 16));
    TEST_ASSERT_EQUAL(64, arena_get_block(arena, a)->size);
    assert_block_list_valid();
}

/** @brief Growing an unmanaged block copies only the memory that was in use. */
void test_arena_realloc_unmanaged_copies_only_used_memory(void) {
    INIT_UNMANAGED(64);
    memset(arena->mem, 0xEE, 64);
    char* a = arena_malloc(arena, 16);
    memset(a, 0xAA, 16);

    char* grown = arena_realloc(arena, a, 48);
    TEST_ASSERT_NOT_NULL(grown);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, grown, 16);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xEE, grown + 16, 32);
}

/** @brief The list stays consistent and the data intact through many mixed operations. */
void test_arena_managed_random_operations(void) {
    enum { SLOTS = 24 };
    unsigned char* ptrs[SLOTS]  = { 0 };
    size_t         sizes[SLOTS] = { 0 };
    uint32_t       seed         = 225;

    INIT_MANAGED(2048, 20);
    for (int i = 0; i < 20000; i++) {
        seed        = seed * 1664525u + 1013904223u;
        int    slot = (int) ((seed >> 16) % SLOTS);
        size_t size = 1 + (seed >> 8) % 200;

        if (!ptrs[slot]) {
            ptrs[slot] = arena_malloc(arena, size);
        } else {
            TEST_ASSERT_EACH_EQUAL_HEX8(slot, ptrs[slot], sizes[slot]);
            if (seed >> 31) {
                TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, ptrs[slot]));
                ptrs[slot] = NULL;
            } else {
                unsigned char* moved = arena_realloc(arena, ptrs[slot], size);
                if (!moved) {
                    continue;
                }
                TEST_ASSERT_EACH_EQUAL_HEX8(slot, moved, size < sizes[slot] ? size : sizes[slot]);
                ptrs[slot] = moved;
            }
        }
        if (ptrs[slot]) {
            sizes[slot] = size;
            memset(ptrs[slot], slot, size);
        }
        assert_block_list_valid();
    }
}

/** @brief A managed arena needs at least one block, and the block array size must not overflow. */
void test_arena_init_managed_invalid_block_count(void) {
    TEST_ASSERT_NULL(arena_init(64, 0, 1));
    TEST_ASSERT_NULL(arena_init(64, SIZE_MAX / sizeof(ArenaBlock) + 2, 1));
    TEST_ASSERT_NULL(arena_init(64, SIZE_MAX, 1));
}

/** @brief An element count and size whose product overflows must not return short memory. */
void test_arena_calloc_overflow(void) {
    INIT_UNMANAGED(64);
    TEST_ASSERT_NULL(arena_calloc(arena, SIZE_MAX / 2 + 2, 2));
    TEST_ASSERT_NULL(arena_calloc(arena, 2, SIZE_MAX / 2 + 2));
    TEST_ASSERT_EQUAL_PTR(arena->mem, arena->ptr);
    arena_destroy(arena);

    INIT_MANAGED(64, 4);
    TEST_ASSERT_NULL(arena_calloc(arena, SIZE_MAX / 2 + 2, 2));
    assert_block_list_valid();
}

/** @brief Huge requests must fail without moving the arena's pointer or changing its blocks. */
void test_arena_malloc_overflow(void) {
    INIT_UNMANAGED(64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));
    void* used = arena->ptr;
    TEST_ASSERT_NULL(arena_malloc(arena, SIZE_MAX - 8));
    TEST_ASSERT_NULL(arena_malloc(arena, SIZE_MAX));
    TEST_ASSERT_EQUAL_PTR(used, arena->ptr);
    arena_destroy(arena);

    INIT_MANAGED(64, 4);
    TEST_ASSERT_NULL(arena_malloc(arena, SIZE_MAX - 8));
    TEST_ASSERT_NULL(arena_malloc(arena, SIZE_MAX));
    assert_block_list_valid();
}

static void assert_aligned(void* p) {
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_EQUAL(0, (uintptr_t) p % ARENA_ALIGNMENT);
}

/** @brief Every pointer is aligned for any type, whatever the earlier request sizes were. */
void test_arena_returns_aligned_pointers(void) {
    for (int managed = 0; managed <= 1; managed++) {
        arena = arena_init(1024, 16, managed);
        assert_aligned(arena_malloc(arena, 3));
        double* d = arena_malloc(arena, sizeof(double));
        assert_aligned(d);
        *d = 1.5;
        assert_aligned(arena_calloc(arena, 5, 1));
        void* p = arena_malloc(arena, 1);
        assert_aligned(p);
        assert_aligned(arena_realloc(arena, p, 33));
        assert_aligned(arena_malloc(arena, 7));
        arena_destroy(arena);
        arena = NULL;
    }
}

/** @brief Padding must not make a request fail that fits in the remaining memory. */
void test_arena_malloc_fills_arena_of_unaligned_size(void) {
    size_t size = 2 * ARENA_ALIGNMENT + 3;
    for (int managed = 0; managed <= 1; managed++) {
        arena = arena_init(size, 4, managed);
        assert_aligned(arena_malloc(arena, 1));
        assert_aligned(arena_malloc(arena, size - ARENA_ALIGNMENT));
        TEST_ASSERT_NULL(arena_malloc(arena, 1));
        if (managed) {
            assert_block_list_valid();
        }
        arena_destroy(arena);
        arena = NULL;
    }
}

/** @brief Shrinking to an unaligned size must leave the following blocks aligned. */
void test_arena_realloc_managed_shrink_stays_aligned(void) {
    INIT_MANAGED(1024, 8);
    void* a = arena_malloc(arena, 64);
    TEST_ASSERT_EQUAL_PTR(a, arena_realloc(arena, a, 3));
    assert_aligned(arena_malloc(arena, 8));
    assert_block_list_valid();

    // Followed by a used block
    void* b = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 8));
    TEST_ASSERT_EQUAL_PTR(b, arena_realloc(arena, b, 1));
    assert_aligned(arena_malloc(arena, 8));
    assert_block_list_valid();
}

/** @brief Like realloc, reallocating NULL allocates a new block. */
void test_arena_realloc_null(void) {
    for (int managed = 0; managed <= 1; managed++) {
        arena   = arena_init(256, 8, managed);
        char* p = arena_realloc(arena, NULL, 32);
        TEST_ASSERT_EQUAL_PTR(arena->mem, p);
        memset(p, 0xAA, 32);
        TEST_ASSERT_NOT_EQUAL(p, arena_malloc(arena, 32));
        TEST_ASSERT_NULL(arena_realloc(arena, NULL, 512));
        arena_destroy(arena);
        arena = NULL;
    }
}

/** @brief Empty allocations must fail instead of sharing an address with the next one. */
void test_arena_zero_size(void) {
    for (int managed = 0; managed <= 1; managed++) {
        arena = arena_init(256, 8, managed);
        TEST_ASSERT_NULL(arena_malloc(arena, 0));
        TEST_ASSERT_NULL(arena_alloc(arena, 0));
        TEST_ASSERT_NULL(arena_calloc(arena, 0, 16));
        TEST_ASSERT_NULL(arena_calloc(arena, 16, 0));
        TEST_ASSERT_NULL(arena_realloc(arena, NULL, 0));

        char* p = arena_malloc(arena, 16);
        TEST_ASSERT_EQUAL_PTR(arena->mem, p);
        memset(p, 0xAA, 16);

        // A size of 0 leaves the block alone
        TEST_ASSERT_NULL(arena_realloc(arena, p, 0));
        TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, p, 16);
        if (managed) {
            TEST_ASSERT_EQUAL(16, arena_get_block(arena, p)->size);
            TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, p));
            assert_block_list_valid();
            TEST_ASSERT_EQUAL(256, arena->head->size);
        }
        arena_destroy(arena);
        arena = NULL;
    }
}

/** @brief A freed pointer cannot be freed, tagged or reallocated again. */
void test_arena_rejects_freed_pointer(void) {
    INIT_MANAGED(1024, 8);
    void* a = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 64));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, a));

    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_free(arena, a));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_set_tag(arena, a, 5));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_get_tag(arena, a));
    TEST_ASSERT_NULL(arena_realloc(arena, a, 16));
    TEST_ASSERT_NULL(arena_realloc(arena, a, 64));
    TEST_ASSERT_NULL(arena_realloc(arena, a, 128));

    ArenaBlock* block = arena_get_block(arena, a);
    TEST_ASSERT_NOT_NULL(block);
    TEST_ASSERT_EQUAL(ARENA_STATUS_FREE, block->status);
    TEST_ASSERT_EQUAL(64, block->size);
    TEST_ASSERT_EQUAL(ARENA_TAG_NONE, block->tag);
    assert_block_list_valid();
}

/** @brief A block grows into the free block after it, without moving. */
void test_arena_realloc_managed_grow_in_place(void) {
    INIT_MANAGED(1024, 10);
    char* p = arena_malloc(arena, 600);
    memset(p, 0xAA, 600);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_set_tag(arena, p, 3));

    TEST_ASSERT_EQUAL_PTR(p, arena_realloc(arena, p, 800));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, p, 600);
    TEST_ASSERT_EQUAL(800, arena_get_block(arena, p)->size);
    TEST_ASSERT_EQUAL(3, arena_get_tag(arena, p));
    assert_block_list_valid();

    // Take all of the free block
    TEST_ASSERT_EQUAL_PTR(p, arena_realloc(arena, p, 1024));
    TEST_ASSERT_NULL(arena_get_block(arena, p)->next);
    assert_block_list_valid();
}

/** @brief Growing in place needs no spare block entry. */
void test_arena_realloc_managed_grow_out_of_blocks(void) {
    INIT_MANAGED(1024, 2);
    void* p = arena_malloc(arena, 64);

    TEST_ASSERT_EQUAL_PTR(p, arena_realloc(arena, p, 128));
    TEST_ASSERT_EQUAL(128, arena_get_block(arena, p)->size);
    assert_block_list_valid();
}

/** @brief Growing in place keeps the following blocks aligned. */
void test_arena_realloc_managed_grow_stays_aligned(void) {
    INIT_MANAGED(1024, 8);
    void* p = arena_malloc(arena, 1);

    TEST_ASSERT_EQUAL_PTR(p, arena_realloc(arena, p, 2 * ARENA_ALIGNMENT + 1));
    TEST_ASSERT_EQUAL(3 * ARENA_ALIGNMENT, arena_get_block(arena, p)->size);
    assert_aligned(arena_malloc(arena, 8));
    assert_block_list_valid();
    arena_destroy(arena);

    // No room for padding at the end of the arena
    size_t size = 2 * ARENA_ALIGNMENT + 3;
    INIT_MANAGED(size, 4);
    p = arena_malloc(arena, 1);
    TEST_ASSERT_EQUAL_PTR(p, arena_realloc(arena, p, size - 1));
    TEST_ASSERT_EQUAL(size, arena_get_block(arena, p)->size);
    assert_block_list_valid();
}

/** @brief A free block that is too small to grow into is left for later requests. */
void test_arena_realloc_managed_grow_past_small_hole(void) {
    INIT_MANAGED(1024, 8);
    char* a    = arena_malloc(arena, 64);
    void* hole = arena_malloc(arena, 64);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 64));
    memset(a, 0xAA, 64);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, hole));

    char* grown = arena_realloc(arena, a, 256);
    TEST_ASSERT_NOT_NULL(grown);
    TEST_ASSERT_TRUE(grown != a);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, grown, 64);
    assert_block_list_valid();
}

/** @brief Copying between blocks never writes past the destination. */
void test_arena_block_copy_bounded(void) {
    INIT_MANAGED(1024, 8);
    ArenaBlock* large = arena_alloc(arena, 64);
    ArenaBlock* small = arena_alloc(arena, 16);
    ArenaBlock* guard = arena_alloc(arena, 16);
    memset(arena_block_ptr(arena, large), 0xAA, 64);
    memset(arena_block_ptr(arena, small), 0xBB, 16);
    memset(arena_block_ptr(arena, guard), 0xCC, 16);

    TEST_ASSERT_EQUAL_PTR(arena_block_ptr(arena, small), arena_block_copy(arena, small, large));
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, arena_block_ptr(arena, small), 16);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xCC, arena_block_ptr(arena, guard), 16);

    // A smaller source only fills the start of the destination
    arena_block_copy(arena, large, guard);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xCC, arena_block_ptr(arena, large), 16);
    TEST_ASSERT_EACH_EQUAL_HEX8(0xAA, (char*) arena_block_ptr(arena, large) + 16, 48);
}

/** @brief A NULL arena or argument is rejected, not dereferenced. */
void test_arena_null_arguments(void) {
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_clear(NULL));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_destroy(NULL));
    TEST_ASSERT_NULL(arena_alloc(NULL, 16));
    TEST_ASSERT_NULL(arena_malloc(NULL, 16));
    TEST_ASSERT_NULL(arena_calloc(NULL, 4, 4));
    TEST_ASSERT_NULL(arena_realloc(NULL, NULL, 16));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_free(NULL, NULL));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_get_tag(NULL, NULL));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_set_tag(NULL, NULL, 1));
    TEST_ASSERT_NULL(arena_get_block(NULL, NULL));
    TEST_ASSERT_NULL(arena_get_block_by_tag(NULL, 1, 0));
    TEST_ASSERT_NULL(arena_get_ptr_by_tag(NULL, 1, 0));
    TEST_ASSERT_NULL(arena_free_block(NULL, NULL));
    TEST_ASSERT_NULL(arena_block_ptr(NULL, NULL));
    TEST_ASSERT_NULL(arena_block_copy(NULL, NULL, NULL));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_dump(NULL, stdout));
    arena_collect_tag(NULL, 1);
    arena_print(NULL);

    INIT_MANAGED(64, 4);
    TEST_ASSERT_NULL(arena_get_block(arena, NULL));
    TEST_ASSERT_NULL(arena_free_block(arena, NULL));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_free(arena, NULL));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_dump(arena, NULL));
    assert_block_list_valid();
}

/** @brief Dumping writes the whole memory of the arena. */
void test_arena_dump(void) {
    char out[65];
    INIT_UNMANAGED(64);
    memset(arena->mem, 0x5A, 64);

    FILE* f = fopen(OUTPUT_FILE, "w+b");
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_dump(arena, f));
    rewind(f);
    TEST_ASSERT_EQUAL(64, fread(out, 1, sizeof(out), f));
    TEST_ASSERT_EACH_EQUAL_HEX8(0x5A, out, 64);
    fclose(f);

    // A stream that cannot be written to
    f = fopen(OUTPUT_FILE, "rb");
    TEST_ASSERT_NOT_NULL(f);
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_dump(arena, f));
    fclose(f);
    remove(OUTPUT_FILE);
}

/** @brief Runs arena_print() and stores what it wrote to stdout in the given buffer. */
static void capture_print(char* out, size_t size) {
    FILE* f = fopen(OUTPUT_FILE, "w+b");
    TEST_ASSERT_NOT_NULL(f);

    fflush(stdout);
    int saved = FD_DUP(FD_OF(stdout));
    FD_DUP2(FD_OF(f), FD_OF(stdout));
    arena_print(arena);
    fflush(stdout);
    FD_DUP2(saved, FD_OF(stdout));
    FD_CLOSE(saved);

    rewind(f);
    out[fread(out, 1, size - 1, f)] = '\0';
    fclose(f);
    remove(OUTPUT_FILE);
}

void test_arena_print_managed(void) {
    char out[512];
    INIT_MANAGED(1024, 8);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_set_tag(arena, arena_malloc(arena, 32), 7));

    capture_print(out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Arena Blocks:"));
    TEST_ASSERT_NOT_NULL(strstr(out, "0\t32\tUSED\t7"));
    TEST_ASSERT_NOT_NULL(strstr(out, "32\t992\tFREE\t-2"));
}

void test_arena_print_unmanaged(void) {
    char out[512];
    INIT_UNMANAGED(1024);

    capture_print(out, sizeof(out));
    TEST_ASSERT_NOT_NULL(strstr(out, "Error: Arena is not managed."));
}

void test_arena_get_ptr_by_tag(void) {
    INIT_MANAGED(1024, 10);
    void* a = arena_malloc(arena, 16);
    void* b = arena_malloc(arena, 16);
    arena_set_tag(arena, a, 8);
    arena_set_tag(arena, b, 8);

    TEST_ASSERT_EQUAL_PTR(a, arena_get_ptr_by_tag(arena, 8, 0));
    TEST_ASSERT_EQUAL_PTR(b, arena_get_ptr_by_tag(arena, 8, 1));
    TEST_ASSERT_NULL(arena_get_ptr_by_tag(arena, 8, 2));
    TEST_ASSERT_NULL(arena_get_ptr_by_tag(arena, 9, 0));
}

void test_arena_get_ptr_by_tag_unmanaged(void) {
    INIT_UNMANAGED(1024);
    TEST_ASSERT_NULL(arena_get_ptr_by_tag(arena, 8, 0));
}

/** @brief A block that has to move keeps its tag. */
void test_arena_realloc_managed_move_keeps_tag(void) {
    INIT_MANAGED(1024, 8);
    void* p = arena_malloc(arena, 16);
    TEST_ASSERT_NOT_NULL(arena_malloc(arena, 16));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_set_tag(arena, p, 7));

    void* moved = arena_realloc(arena, p, 64);
    TEST_ASSERT_NOT_NULL(moved);
    TEST_ASSERT_TRUE(moved != p);
    TEST_ASSERT_EQUAL(7, arena_get_tag(arena, moved));
    assert_block_list_valid();
}

/** @brief An untagged block is told apart from a missing one. */
void test_arena_get_tag_untagged(void) {
    INIT_MANAGED(1024, 8);
    char* p = arena_malloc(arena, 16);

    TEST_ASSERT_NOT_EQUAL(ARENA_FAILURE, ARENA_TAG_NONE);
    TEST_ASSERT_EQUAL(ARENA_TAG_NONE, arena_get_tag(arena, p));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_get_tag(arena, p + 1));

    // ARENA_FAILURE cannot be used as a tag, while ARENA_TAG_NONE removes one
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_set_tag(arena, p, 5));
    TEST_ASSERT_EQUAL(ARENA_FAILURE, arena_set_tag(arena, p, ARENA_FAILURE));
    TEST_ASSERT_EQUAL(5, arena_get_tag(arena, p));
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_set_tag(arena, p, ARENA_TAG_NONE));
    TEST_ASSERT_EQUAL(ARENA_TAG_NONE, arena_get_tag(arena, p));
}

/** @brief Untagged blocks can be looked up, but not collected. */
void test_arena_collect_tag_none(void) {
    INIT_MANAGED(1024, 8);
    void* p = arena_malloc(arena, 16);

    arena_collect_tag(arena, ARENA_TAG_NONE);
    TEST_ASSERT_EQUAL(ARENA_STATUS_USED, arena_get_block(arena, p)->status);
    TEST_ASSERT_EQUAL_PTR(p, arena_get_ptr_by_tag(arena, ARENA_TAG_NONE, 0));
}

/** @brief Matches are counted in memory order, whichever entries track the blocks. */
void test_arena_get_by_tag_memory_order(void) {
    INIT_MANAGED(1024, 8);
    void* first = arena_malloc(arena, 64);
    void* last  = arena_malloc(arena, 16);
    TEST_ASSERT_EQUAL(ARENA_SUCCESS, arena_free(arena, first));

    // Splitting the hole tracks these two with entries out of order
    void* a = arena_malloc(arena, 16);
    void* b = arena_malloc(arena, 16);
    arena_set_tag(arena, a, 1);
    arena_set_tag(arena, b, 1);
    arena_set_tag(arena, last, 1);

    TEST_ASSERT_EQUAL_PTR(a, arena_get_ptr_by_tag(arena, 1, 0));
    TEST_ASSERT_EQUAL_PTR(b, arena_get_ptr_by_tag(arena, 1, 1));
    TEST_ASSERT_EQUAL_PTR(last, arena_get_ptr_by_tag(arena, 1, 2));
    TEST_ASSERT_NULL(arena_get_ptr_by_tag(arena, 1, 3));
}

/** @brief Freeing a merged-away entry again must leave it available for later blocks. */
void test_arena_free_block_merged_entry(void) {
    INIT_MANAGED(1024, 3);
    ArenaBlock* a = arena_alloc(arena, 16);
    ArenaBlock* b = arena_alloc(arena, 16);

    arena_free_block(arena, a);
    arena_free_block(arena, b);
    TEST_ASSERT_NULL(arena_free_block(arena, b));
    TEST_ASSERT_EQUAL(ARENA_STATUS_UNDEFINED, b->status);

    TEST_ASSERT_NOT_NULL(arena_alloc(arena, 16));
    TEST_ASSERT_NOT_NULL(arena_alloc(arena, 16));
    assert_block_list_valid();
}

/** @brief The position pointer is set in both modes. */
void test_arena_init_sets_ptr(void) {
    for (int managed = 0; managed <= 1; managed++) {
        arena = arena_init(64, 4, managed);
        TEST_ASSERT_EQUAL_PTR(arena->mem, arena->ptr);
        arena_destroy(arena);
        arena = NULL;
    }
}

void test_arena_version(void) { TEST_ASSERT_EQUAL_STRING(ARENA_VERSION, arena_version()); }
