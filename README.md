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
be managed internally. See
[arena modes and block limits](https://github.com/bmoneill/arena/blob/main/docs/arenas.md)
for the details.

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

## Testing

In addition to the build requirements, the tests need:

- [Ruby](https://www.ruby-lang.org/), to generate the test runners
- gcov (included with GCC and the Xcode Command Line Tools), for coverage (not
  needed on Windows)

```shell
git submodule update --init
cmake -S . -B build -DARENA_TEST=ON
cmake --build build
cd build
ctest --verbose
```

## Benchmarks

`bench/bench.c` compares arena with the C library's `malloc` and `free`. It
requires a POSIX system for `clock_gettime`.

```shell
cmake -S . -B build -DARENA_BENCH=ON -DARENA_TEST=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/bench/arena_bench
```

Keep tests disabled, since `-DARENA_TEST=ON` adds sanitizers and coverage
instrumentation.

It reports the median time in nanoseconds for two workloads:

- Bulk: allocate `n` blocks, then release them all (`arena_clear` for arenas).
- Churn: keep `n` blocks live, and repeatedly free a random one and allocate a
  replacement. Timing starts after 10 replacements per live block, once
  fragmentation has settled. Unmanaged arenas cannot free single blocks, so they
  are not included.

Arenas are created before timing starts. Unmanaged arenas are much faster than
`malloc`. Managed arenas search their blocks linearly, so they are slower than
`malloc`, and the gap grows with the number of blocks.

### Sample Run

Release build on an Apple A18 Pro (macOS 27.3.1, Apple clang 21.0.0). Results
vary between machines.

```
Bulk: ns per allocation, including release
      n   size     malloc  unmanaged    managed
    100     16       12.5        3.1       57.7
   1000     16       12.2        3.0      552.3
  10000     16       12.1        3.0     7147.6
    100     64       12.8        3.0       58.2
   1000     64       13.6        3.2      554.7
  10000     64       13.2        3.3     7166.4
    100   1024       30.1        3.2       58.3
   1000   1024       27.1        3.1      552.5
  10000   1024       27.7        3.1     7133.4

Churn (64 B): ns per free and allocation
   live     malloc    managed
    100       13.3       89.9
   1000       18.4      804.9
  10000       26.9    11427.5

Churn (16-256 B): ns per free and allocation
   live     malloc    managed
    100       24.6      197.4
   1000       25.1     1167.2
  10000       38.7    54331.0
```

In this run, unmanaged arenas were about 4 to 9 times faster than `malloc` in
the bulk workload.

## Documentation

- [Arena modes and block limits](https://github.com/bmoneill/arena/blob/main/docs/arenas.md):
  how managed and unmanaged arenas behave, and what `maxBlocks` limits.
- [API reference](https://bmoneill.github.io/arena/)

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
