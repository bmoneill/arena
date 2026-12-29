#ifndef ARENA_H
#define ARENA_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <arena/version.h>

/**
 * @brief ArenaBlock status enum.
 */
typedef enum {
    ARENA_STATUS_FREE      = 0,
    ARENA_STATUS_USED      = 1,
    ARENA_STATUS_UNDEFINED = 2
} ArenaStatus;

/**
 * @brief Tag of a block that has none. It differs from ARENA_FAILURE, so that arena_get_tag() can tell
 * an untagged block from a missing one.
 */
#define ARENA_TAG_NONE (-2)

/**
 * @brief Success status.
 */
#define ARENA_SUCCESS 0

/**
 * @brief Failure status.
 */
#define ARENA_FAILURE (-1)

/**
 * @brief Union of the types with the strictest alignment requirements. C99 has no max_align_t.
 */
typedef union {
    long long   l;
    double      d;
    long double ld;
    void*       p;
    void (*f)(void);
} ArenaMaxAlign;

/**
 * @brief Helper for computing ARENA_ALIGNMENT.
 */
typedef struct {
    char          c;
    ArenaMaxAlign u;
} ArenaAlignProbe;

/**
 * @brief Alignment of every pointer returned by an arena.
 */
#define ARENA_ALIGNMENT offsetof(ArenaAlignProbe, u)

/**
 * @struct ArenaBlock
 * @brief Arena block structure
 *
 * This structure represents a block of memory within an arena.
 * It contains information about the block's index, size, tag, status, and pointers to the next and previous blocks.
 */
typedef struct arena_block_s {
    size_t                idx; //!< The index of the block within the arena.
    size_t                size; //!< The size of the block in bytes.
    int                   tag; //!< An optional tag associated with the block.
    ArenaStatus           status; //!< The status of the block (free, used, or undefined).
    struct arena_block_s* next; //!< A pointer to the next block in the arena.
    struct arena_block_s* prev; //!< A pointer to the previous block in the arena.
} ArenaBlock;

/**
 * @struct Arena
 * @brief Arena structure
 *
 * This structure represents an arena of memory.
 * It contains information about the arena's memory, pointer, head block, size, maximum block
 * count, and management status.
 */
typedef struct {
    void*       mem; //!< A pointer to the memory block of the arena.
    void*       ptr; //!< The current position in an unmanaged arena. Managed arenas do not move it.
    ArenaBlock* head; //!< A pointer to the head block of the arena.
    size_t      size; //!< The size of the memory block in bytes.
    size_t      maxBlocks; //!< The maximum number of blocks that can be allocated in the arena.
    int         managed; //!< A flag indicating whether the arena is managed or not.
} Arena;

/**
 * @brief Get pointer from ArenaBlock
 *
 * @param arena Pointer to the Arena structure.
 * @param block Pointer to an ArenaBlock of the arena.
 * @return Pointer to the block's memory, or NULL if an argument is NULL.
 */
static inline void* arena_block_ptr(const Arena* arena, const ArenaBlock* block) {
    if (!arena || !block) {
        return NULL;
    }
    return (char*) arena->mem + block->idx;
}

/**
 * @brief Copy data from src to dst
 *
 * No more than the smaller of the two block sizes is copied.
 *
 * @param arena Pointer to the Arena structure.
 * @param dst Pointer to the ArenaBlock to copy to.
 * @param src Pointer to the ArenaBlock to copy from. It must not be dst.
 * @return Pointer to the memory of dst, or NULL if an argument is NULL.
 */
static inline void*
arena_block_copy(const Arena* arena, const ArenaBlock* dst, const ArenaBlock* src) {
    if (!arena || !dst || !src) {
        return NULL;
    }
    return memcpy(arena_block_ptr(arena, dst),
                  arena_block_ptr(arena, src),
                  src->size < dst->size ? src->size : dst->size);
}

#ifdef __cplusplus
extern "C" {
#endif

/* Init/deinit/helpers */

/**
 * @brief Initializes an Arena with a given size.
 *
 * @param size The total size of the arena to allocate.
 * @param maxBlocks The maximum number of blocks that can be allocated at once.
 * @param managed If non-zero, the arena will manage blocks, allowing for freeing and dynamic reallocation.
 * @return A pointer to the initialized Arena structure, or NULL on failure. A managed arena needs
 * maxBlocks to be at least 1.
 */
Arena* arena_init(size_t size, size_t maxBlocks, int managed);

/**
 * @brief Clears the arena.
 *
 * This function clears the arena.
 * - If the arena is managed, it resets all blocks to their initial state.
 * - If the arena is unmanaged, it simply resets the pointer to the start of the memory block.
 *
 * @param arena Pointer to the Arena structure to clear.
 * @return ARENA_SUCCESS, or ARENA_FAILURE if arena is NULL.
 */
int arena_clear(Arena* arena);

/**
 * @brief Destroys the given Arena, freeing all associated memory.
 *
 * @param arena Pointer to the Arena structure to destroy. Like free(), NULL is ignored.
 * @return ARENA_SUCCESS.
 */
int arena_destroy(Arena* arena);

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
 * @return Pointer to the next ArenaBlock after the freed space, or NULL if there is none, an argument
 * is NULL or block no longer describes a block because it has been merged into another one.
 */
ArenaBlock* arena_free_block(Arena* arena, ArenaBlock* block);

/**
 * @brief Retrieves the ArenaBlock corresponding to the given pointer.
 *
 * This function can only be used if the arena is in managed mode. The block may be free, so check its
 * status.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @return Pointer to the corresponding ArenaBlock, or NULL if not found.
 */
ArenaBlock* arena_get_block(Arena* arena, void* p);

/**
 * @brief Allocates a block of memory of the specified size within the arena.
 *
 * This function can only be used if the arena is in managed mode. The block's size is rounded up to a
 * multiple of ARENA_ALIGNMENT, except at the end of an arena that has no room for the padding. If all
 * maxBlocks blocks are in use, only a free block of exactly the rounded size can be allocated.
 *
 * @param arena Pointer to the Arena structure.
 * @param size Size of the memory block to allocate.
 * @return Pointer to the allocated ArenaBlock, or NULL if size is 0 or allocation fails.
 */
ArenaBlock* arena_alloc(Arena* arena, size_t size);

/**
 * @brief Dumps the raw memory of the arena to the given file stream.
 *
 * @param arena Pointer to the Arena structure.
 * @param f File stream to write the memory dump to.
 * @return ARENA_SUCCESS on success, or ARENA_FAILURE if an argument is NULL or the write fails. An
 * error in buffered data may only be reported by a later fflush() or fclose().
 */
int arena_dump(Arena* arena, FILE* f);

/**
 * @brief Prints a human-readable representation of the arena's blocks to stdout.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 */
void arena_print(Arena* arena);

/* Standard memory management functions */

/**
 * @brief Allocates a block of memory of the specified size within the arena.
 *
 * The returned pointer is aligned to ARENA_ALIGNMENT. Nothing is allocated if size is 0.
 *
 * @param arena Pointer to the Arena structure.
 * @param size Size of the memory block to allocate.
 * @return Pointer to the allocated memory, or NULL if size is 0 or allocation fails.
 */
void* arena_malloc(Arena* arena, size_t size);

/**
 * @brief Allocates memory for an array of elements, initializing all bytes to zero.
 *
 * @param arena Pointer to the Arena structure.
 * @param num Number of elements to allocate.
 * @param size Size of each element.
 * @return Pointer to the allocated memory, or NULL if num or size is 0 or on failure.
 */
void* arena_calloc(Arena* arena, size_t num, size_t size);

/**
 * @brief Reallocates a block of memory to a new size within the arena.
 *
 * If the arena is managed, shrinking happens in place. The block keeps its old size if there is no
 * spare block to track the released memory. Growing also happens in place if the next block is free
 * and large enough. The block keeps its tag, also when it moves. If reallocation fails, the existing
 * block is unchanged.
 *
 * Unlike some implementations of realloc(), a size of 0 does not free the block. It returns NULL and
 * leaves the block unchanged; use arena_free() to release it.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the existing memory block, or NULL to allocate a new one.
 * @param size New size for the memory block.
 * @return Pointer to the reallocated memory, or NULL if size is 0, p is not a block in use (managed
 * mode only) or on failure.
 */
void* arena_realloc(Arena* arena, void* p, size_t size);

/**
 * @brief Frees a block of memory within the arena.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block to free.
 * @return ARENA_SUCCESS on success, or ARENA_FAILURE on failure, for example if the block has already
 * been freed.
 */
int arena_free(Arena* arena, void* p);

/* Tagging stuff */

/**
 * @brief Retrieves the tag associated with a memory block.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @return The tag of the block, ARENA_TAG_NONE if it has none, or ARENA_FAILURE if no block in use is
 * found.
 */
int arena_get_tag(Arena* arena, void* p);

/**
 * @brief Sets the tag for a memory block.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param p Pointer to the memory block.
 * @param tag The tag value to set, or ARENA_TAG_NONE to remove the tag. ARENA_FAILURE is reserved.
 * @return ARENA_SUCCESS on success, ARENA_FAILURE if no block in use is found or tag is
 * ARENA_FAILURE.
 */
int arena_set_tag(Arena* arena, void* p, int tag);

/**
 * @brief Frees all memory blocks with the specified tag.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to collect. Nothing is freed for ARENA_TAG_NONE.
 */
void arena_collect_tag(Arena* arena, int tag);

/**
 * @brief Retrieves the n-th block with the specified tag.
 *
 * Only blocks in use are counted, in memory order, so block 0 has the lowest address. ARENA_TAG_NONE
 * finds untagged blocks.
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to search for.
 * @param n The index of the block to retrieve, counting from 0.
 * @return Pointer to the n-th ArenaBlock with the specified tag, or NULL if not found.
 */
ArenaBlock* arena_get_block_by_tag(Arena* arena, int tag, int n);

/**
 * @brief Retrieves the pointer to the n-th block with the specified tag.
 *
 * Blocks are counted as in arena_get_block_by_tag().
 *
 * This function can only be used if the arena is in managed mode.
 *
 * @param arena Pointer to the Arena structure.
 * @param tag The tag value to search for.
 * @param n The index of the block to retrieve, counting from 0.
 * @return Pointer to the n-th memory block with the specified tag, or NULL if not found.
 */
void* arena_get_ptr_by_tag(Arena* arena, int tag, int n);

/**
 * @brief Retrieves the version of the arena library.
 *
 * @return String containing the version information.
 */
const char* arena_version(void);

#ifdef __cplusplus
}
#endif

#endif
