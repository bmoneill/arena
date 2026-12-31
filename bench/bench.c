/*
 * Benchmarks arena against the C library's malloc and free.
 *
 * Bulk: allocate n blocks, then release them all (arena_clear for arenas).
 * Churn: keep n blocks live, then repeatedly free a random one and allocate a replacement.
 * Timing starts after BENCH_SETTLE such replacements per block.
 *
 * Each result is the median of BENCH_REPS timed runs, after one warmup run.
 */
#include "arena/arena.h"

#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#define BENCH_REPS    9
#define BENCH_COUNTS  3
#define BENCH_MAX_MIX 256
/* Untimed churn operations per live block, to reach a steady state */
#define BENCH_SETTLE 10

/* Keeps the compiler from removing allocations */
static void* volatile sink;
static uint32_t     rngState;

static const size_t counts[BENCH_COUNTS] = { 100, 1000, 10000 };
static const size_t sizes[]              = { 16, 64, 1024 };

typedef enum { BENCH_MALLOC, BENCH_UNMANAGED, BENCH_MANAGED } BenchKind;

static double now_ns(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double) t.tv_sec * 1e9 + (double) t.tv_nsec;
}

/* xorshift32, so that every allocator sees the same sequence */
static uint32_t rng(void) {
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return rngState;
}

static void touch(void* p) {
    if (!p) {
        fprintf(stderr, "Error: allocation failed\n");
        exit(EXIT_FAILURE);
    }
    *(char*) p = 1;
    sink       = p;
}

static int compare_double(const void* a, const void* b) {
    double x = *(const double*) a;
    double y = *(const double*) b;
    return (x > y) - (x < y);
}

static double median(double* results) {
    qsort(results, BENCH_REPS, sizeof(double), compare_double);
    return results[BENCH_REPS / 2];
}

static Arena* create_arena(size_t size, size_t maxBlocks, int managed) {
    Arena* arena = arena_init(size, maxBlocks, managed);
    if (!arena) {
        fprintf(stderr, "Error: arena_init failed\n");
        exit(EXIT_FAILURE);
    }
    return arena;
}

static void* bench_alloc(Arena* arena, size_t size) {
    return arena ? arena_malloc(arena, size) : malloc(size);
}

/* Returns nanoseconds per allocation, including the release */
static double bench_bulk(BenchKind kind, size_t n, size_t size) {
    Arena* arena = NULL;
    void** ptrs  = malloc(n * sizeof(void*));
    size_t rounds;
    double results[BENCH_REPS];

    touch(ptrs);
    if (kind != BENCH_MALLOC) {
        arena = create_arena(n * size, n + 1, kind == BENCH_MANAGED);
    }

    /* Managed arenas are much slower, so they run fewer rounds */
    if (kind == BENCH_MANAGED) {
        rounds = n <= 100 ? 2000 : n <= 1000 ? 100 : 1;
    } else {
        rounds = 2000000 / n;
    }

    for (int rep = -1; rep < BENCH_REPS; rep++) {
        double start = now_ns();
        for (size_t round = 0; round < rounds; round++) {
            for (size_t i = 0; i < n; i++) {
                ptrs[i] = bench_alloc(arena, size);
                touch(ptrs[i]);
            }
            if (arena) {
                arena_clear(arena);
            } else {
                for (size_t i = 0; i < n; i++) {
                    free(ptrs[i]);
                }
            }
        }
        if (rep >= 0) {
            results[rep] = (now_ns() - start) / (double) (rounds * n);
        }
    }

    if (arena) {
        arena_destroy(arena);
    }
    free(ptrs);
    return median(results);
}

/* A size of 0 selects a random size from 16 to BENCH_MAX_MIX */
static size_t churn_size(size_t size) {
    return size ? size : 16 * (1 + rng() % (BENCH_MAX_MIX / 16));
}

/* Frees a random block and allocates a replacement, ops times */
static void churn(Arena* arena, void** ptrs, size_t n, size_t size, size_t ops) {
    for (size_t op = 0; op < ops; op++) {
        size_t i = rng() % n;
        if (arena) {
            arena_free(arena, ptrs[i]);
        } else {
            free(ptrs[i]);
        }
        ptrs[i] = bench_alloc(arena, churn_size(size));
        touch(ptrs[i]);
    }
}

/* Returns nanoseconds per free and allocation pair. A size of 0 selects mixed sizes. */
static double bench_churn(BenchKind kind, size_t n, size_t size) {
    Arena* arena = NULL;
    void** ptrs  = malloc(n * sizeof(void*));
    size_t ops;
    double results[BENCH_REPS];

    touch(ptrs);
    if (kind == BENCH_MANAGED) {
        /* Leave room for fragmentation */
        arena = create_arena(n * BENCH_MAX_MIX * 2, n * 2 + 2, 1);
        ops   = n <= 100 ? 200000 : n <= 1000 ? 20000 : 2000;
    } else {
        ops = 1000000;
    }

    rngState = 12345;
    for (size_t i = 0; i < n; i++) {
        ptrs[i] = bench_alloc(arena, churn_size(size));
        touch(ptrs[i]);
    }
    /* Fragmentation, and with it the cost, grows until the blocks have been replaced several times */
    churn(arena, ptrs, n, size, n * BENCH_SETTLE);

    for (int rep = -1; rep < BENCH_REPS; rep++) {
        double start = now_ns();
        churn(arena, ptrs, n, size, ops);
        if (rep >= 0) {
            results[rep] = (now_ns() - start) / (double) ops;
        }
    }

    if (arena) {
        arena_destroy(arena);
    } else {
        for (size_t i = 0; i < n; i++) {
            free(ptrs[i]);
        }
    }
    free(ptrs);
    return median(results);
}

int main(void) {
    printf("Bulk: ns per allocation, including release\n");
    printf("%7s %6s %10s %10s %10s\n", "n", "size", "malloc", "unmanaged", "managed");
    for (size_t s = 0; s < sizeof(sizes) / sizeof(sizes[0]); s++) {
        for (size_t c = 0; c < BENCH_COUNTS; c++) {
            printf("%7zu %6zu %10.1f %10.1f %10.1f\n",
                   counts[c],
                   sizes[s],
                   bench_bulk(BENCH_MALLOC, counts[c], sizes[s]),
                   bench_bulk(BENCH_UNMANAGED, counts[c], sizes[s]),
                   bench_bulk(BENCH_MANAGED, counts[c], sizes[s]));
        }
    }

    for (int mixed = 0; mixed <= 1; mixed++) {
        size_t size = mixed ? 0 : 64;

        printf("\nChurn (%s): ns per free and allocation\n", mixed ? "16-256 B" : "64 B");
        printf("%7s %10s %10s\n", "live", "malloc", "managed");
        for (size_t c = 0; c < BENCH_COUNTS; c++) {
            printf("%7zu %10.1f %10.1f\n",
                   counts[c],
                   bench_churn(BENCH_MALLOC, counts[c], size),
                   bench_churn(BENCH_MANAGED, counts[c], size));
        }
    }

    return EXIT_SUCCESS;
}
