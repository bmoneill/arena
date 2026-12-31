# Arena Modes and Block Limits

## Managed and Unmanaged Arenas

The last argument of `arena_init` selects the mode. A managed arena (non-zero)
keeps track of its blocks:

- `arena_free` releases a block and merges it with free neighbors. It returns
  `ARENA_FAILURE` for a pointer that is already free.
- `arena_realloc` shrinks a block in place. Growing a block may move it, so use
  the returned pointer.
- Tags can be used.

An unmanaged arena (zero) only advances a pointer:

- Single blocks cannot be released, and tags and block functions do not work.
- `arena_realloc` allocates new memory and copies to it. The old memory is not
  reused until the arena is cleared.
- `maxBlocks` is ignored.

In both modes:

- An arena does not grow. An allocation that does not fit returns NULL, as does
  `arena_malloc(arena, 0)`.
- Returned pointers are aligned to `ARENA_ALIGNMENT`. Sizes are rounded up to a
  multiple of it, so an allocation can use more space than was requested.
- `arena_realloc(arena, NULL, size)` allocates a new block. If `arena_realloc`
  fails, the old block is unchanged.
- `arena_clear` releases all allocations but keeps the arena.

## Block Limits

In a managed arena, `maxBlocks` must be at least 1. It limits used blocks and
free fragments together, including the free space at the end of the arena. An
allocation can therefore fail with fewer than `maxBlocks` blocks in use. When
the limit is reached:

- An allocation only succeeds if a free block has exactly the rounded size.
- `arena_realloc` may leave a block at its old size instead of shrinking it.

`arena_alloc`, `arena_get_block` and `arena_get_block_by_tag` return pointers to
the arena's block metadata. Freeing, reallocating, collecting a tag or clearing
can merge or reuse these entries, so do not keep the pointers across such calls.
