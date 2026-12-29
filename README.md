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
    <a href="https://oneill.sh/coverage/arena"><img src="https://oneill.sh/coverage/arena" alt="Coverage" /></a>
</div>

## Table of Contents

- [Overview](#overview)
- [Features](#features)
- [Building](#building)
- [Testing](#testing)
- [Benchmarks](#benchmarks)
- [Library Documentation](#documentation)
- [Further Reading](#further-reading)
- [Bugs](#bugs)
- [License](#license)

## Overview

This is an Arena memory manager with basic bookkeeping and support for basic
memory management functions (malloc, calloc, realloc, memcpy, and free). Arena
memory managers are useful for short-lived data, such as game state information,
ASTs, and other use-cases where the needed size is predictable and speed is
important. Arenas can also be easily dumped for debugging.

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
- [Cmake](https://cmake.org/) 3.31.6 or higher
- A C99 compatible compiler (e.g. clang, gcc)

### Steps

```shell
# build library
cmake -S . -B build
cmake --build build

# install
cmake --install build
```

## Testing

```shell
git submodule update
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
    100     16       17.9        1.9       59.9
   1000     16       12.5        2.0      582.6
  10000     16       12.3        1.9     7085.9
    100     64       12.2        1.8       56.1
   1000     64       12.8        1.8      546.8
  10000     64       12.7        2.2     7102.8
    100   1024       19.7        1.9       57.7
   1000   1024       25.2        2.0      559.1
  10000   1024       25.5        2.0     7123.2

Churn (64 B): ns per free and allocation
   live     malloc    managed
    100       12.7       85.5
   1000       18.4      798.2
  10000       26.6    11552.0

Churn (16-256 B): ns per free and allocation
   live     malloc    managed
    100       24.9      201.1
   1000       25.5     1213.8
  10000       40.4    33488.0
```

In this run, unmanaged arenas were about 6 to 13 times faster than `malloc` in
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
the terms of the MIT License. See [LICENSE](LICENSE) for the license terms.
