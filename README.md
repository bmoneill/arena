<div align="center">
    <h1><b>arena</b></h1>
    <h4>An Arena memory manager</h4>
    <a href="https://github.com/bmoneill/arena/actions/workflows/ci-linux.yml">
        <img alt="Linux Build Status" src="https://github.com/bmoneill/arena/actions/workflows/ci-linux.yml/badge.svg?branch=main" />
    </a>
    <a href="https://github.com/bmoneill/arena/actions/workflows/ci-macos.yml">
        <img alt="macOS Build Status" src="https://github.com/bmoneill/arena/actions/workflows/ci-macos.yml/badge.svg?branch=main" />
    </a>
    <a href="https://github.com/bmoneill/arena/actions/workflows/ci-windows.yml">
        <img alt="Windows Build Status" src="https://github.com/bmoneill/arena/actions/workflows/ci-windows.yml/badge.svg?branch=main" />
    </a>
    <a href="https://bmoneill.github.io/arena">
        <img alt="Doxygen Status" src="https://github.com/bmoneill/arena/actions/workflows/doxygen.yml/badge.svg?branch=main" />
    </a>
    <a href="https://github.com/bmoneill/arena/actions/workflows/clang-format.yml">
    <img alt="Clang-format status" src="https://github.com/bmoneill/arena/actions/workflows/clang-format.yml/badge.svg?branch=main" />
    </a>
    <a href="https://coveralls.io/github/bmoneill/arena?branch=main"><img src="https://coveralls.io/repos/github/bmoneill/arena/badge.svg?branch=main" alt="Coverage" /></a>
</div>

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Building](#building)
- [Usage](#usage)
- [Testing](#testing)
- [Benchmarks](#benchmarks)
- [Library Documentation](#documentation)
- [Further Reading](#further-reading)
- [Bugs](#bugs)
- [License](#license)

## Overview

This is an Arena memory manager with basic bookkeeping and support for basic
memory management functions (malloc, calloc, realloc, and free). Arena memory
managers are useful for short-lived data, such as game state information, ASTs,
and other use-cases where the needed size is predictable and speed is important.
Arenas can also be easily dumped for debugging.

## Features

- Bookkeeping: Block metadata is internally stored. When a block is freed, that
  memory may be used by a newly allocated block.
- Tagging: Each block can have an assigned integer tag. It is possible to find a
  block by its tag or free all blocks with a given tag.

Bookkeeping can be disabled for better performance, but tags will not work. When
an Arena is initialized with `managed` set to `false`, whenever malloc or calloc
is called, an internal pointer will simply be incremented, and blocks will not
be managed internally.

## Building

### Requirements

- A Unix-like environment (e.g. Linux, macOS, WSL, MinGW)
- [Cmake](https://cmake.org/) 3.16 or higher
- A C99 compatible compiler (e.g. clang, gcc)

### Steps

```shell
# build library
cmake -S . -B build
cmake --build build

# install
cmake --install build
```

## Usage

```c
#include <arena/arena.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    /* A managed arena with 1024 bytes and room for 16 blocks */
    Arena* arena = arena_init(1024, 16, 1);
    if (!arena) {
        return EXIT_FAILURE;
    }

    int*  numbers = arena_malloc(arena, 8 * sizeof(int));
    char* name    = arena_malloc(arena, 32);
    if (!numbers || !name) {
        arena_destroy(arena);
        return EXIT_FAILURE;
    }

    for (int i = 0; i < 8; i++) {
        numbers[i] = i * i;
    }
    snprintf(name, 32, "squares");
    printf("%s: %d\n", name, numbers[7]);

    arena_free(arena, name); /* Releases one block */
    arena_destroy(arena); /* Releases the arena and everything in it */
    return EXIT_SUCCESS;
}
```

### Including and Linking

Include the header as `<arena/arena.h>`. There is a shared library,
`arena::arena`, and a static library, `arena::arena_static`.

With CMake, either add the source tree to your project:

```cmake
add_subdirectory(arena)
target_link_libraries(myapp PRIVATE arena::arena_static)
```

or use an installed copy:

```cmake
find_package(arena REQUIRED)
target_link_libraries(myapp PRIVATE arena::arena)
```

An installed copy can also be found with `pkg-config`:

```shell
cc -std=c99 main.c $(pkg-config --cflags --libs arena) -o main
```

### Managed and Unmanaged Arenas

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

### Block Limits

In a managed arena, `maxBlocks` must be at least 1. It limits used blocks and
free fragments together, including the free space at the end of the arena. An
allocation can therefore fail with fewer than `maxBlocks` blocks in use. When
the limit is reached:

- An allocation only succeeds if a free block has exactly the rounded size.
- `arena_realloc` may leave a block at its old size instead of shrinking it.

`arena_alloc`, `arena_get_block` and `arena_get_block_by_tag` return pointers to
the arena's block metadata. Freeing, reallocating, collecting a tag or clearing
can merge or reuse these entries, so do not keep the pointers across such calls.

## Testing

In addition to the build requirements, the tests need:

- [Ruby](https://www.ruby-lang.org/), to generate the test runners
- gcov (included with GCC and the Xcode Command Line Tools), for coverage (not
  needed on Windows)

```shell
git submodule update --init
cmake -S . -B build -DTEST=ON
cmake --build build
cd build
ctest --verbose
```

## Benchmarks

`bench/bench.c` compares arena with the C library's `malloc` and `free`. It
requires a POSIX system for `clock_gettime`.

```shell
cmake -S . -B build -DBENCH=ON -DTEST=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/bench/arena_bench
```

Keep tests disabled, since `-DTEST=ON` adds sanitizers and coverage
instrumentation.

It reports the median time in nanoseconds for two workloads:

- Bulk: allocate `n` blocks, then release them all (`arena_clear` for arenas).
- Churn: keep `n` blocks live, and repeatedly free a random one and allocate a
  replacement. Unmanaged arenas cannot free single blocks, so they are not
  included.

Arenas are created before timing starts. Unmanaged arenas are much faster than
`malloc`. Managed arenas search their blocks linearly, so they are slower than
`malloc`, and the gap grows with the number of blocks.

### Sample Run

Release build on an Apple A18 Pro (macOS 27.3.1, Apple clang 21.0.0). Results
vary between machines.

```
Bulk: ns per allocation, including release
      n   size     malloc  unmanaged    managed
    100     16       11.6        3.0       55.9
   1000     16       11.6        3.0      542.8
  10000     16       11.8        3.1     7051.3
    100     64       12.9        3.0       55.1
   1000     64       12.7        3.0      532.8
  10000     64       12.4        3.2     7080.3
    100   1024       20.1        3.0       55.7
   1000   1024       25.5        3.1      531.0
  10000   1024       27.6        3.1     7116.7

Churn (64 B): ns per free and allocation
   live     malloc    managed
    100       13.4       87.1
   1000       18.3      803.6
  10000       26.5    11482.5

Churn (16-256 B): ns per free and allocation
   live     malloc    managed
    100       24.4      196.6
   1000       24.7     1155.2
  10000       38.3    30281.5
```

In this run, unmanaged arenas were about 4 to 9 times faster than `malloc` in
the bulk workload.

## Documentation

[Library documentation is available here](https://bmoneill.github.io/arena/).

## Further Reading

- [Fallout's Memory Model](https://youtu.be/6kB_fko6SIg)
- [Untangling Lifetimes: The Arena Allocator](https://www.rfleury.com/p/untangling-lifetimes-the-arena-allocator)

## Bugs

If you find a bug, submit an issue, PR, or email me with a description and/or patch.

## License

Copyright (c) 2025-2026 Ben O'Neill <ben@oneill.sh>. This work is released under
the terms of the MIT License. See
[LICENSE](https://github.com/bmoneill/arena/blob/main/LICENSE) for the license
terms.
