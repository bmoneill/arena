cmake_minimum_required(VERSION 3.16)
project("libarena" VERSION 0.1.0 LANGUAGES C)
include(CTest)

option(TEST "Enable tests" OFF)
option(BENCH "Build benchmarks" OFF)
option(ARENA_WERROR "Treat compiler warnings as errors" OFF)

# Version, with the git hash appended when building from a checkout. Don't ask git
# otherwise, so that a copy inside another repository doesn't get that repository's hash.
set(ARENA_VERSION_STRING "${PROJECT_VERSION}")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_COMMIT_HASH
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
    )
    if(GIT_COMMIT_HASH)
        string(APPEND ARENA_VERSION_STRING "+${GIT_COMMIT_HASH}")
    endif()
endif()

# C standard
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=c99 -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700 -D_FILE_OFFSET_BITS=64")

# Warnings
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -Wextra -Wpedantic -Wno-missing-field-initializers")
if(ARENA_WERROR)
  set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Werror")
endif()

function(Build_Library)
  add_subdirectory(src)
endfunction()

function(Build_Tests)
  if(NOT WIN32)
    set(CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/CMakeModules)
    include(CodeCoverage)

    # Code that links to the instrumented libraries needs the sanitizer runtimes too
    target_link_options(arena PUBLIC -fsanitize=address,undefined)
    target_link_options(arena_static PUBLIC -fsanitize=address,undefined)

    # Only measure coverage of the library, not of the tests or Unity
    target_compile_options(arena_static PRIVATE -fprofile-arcs -ftest-coverage)
    target_link_options(arena_static PUBLIC -fprofile-arcs)
  endif()
  add_subdirectory(external)
  add_subdirectory(test)
endfunction()

# Set before adding the library, so that it is instrumented too
if(TEST)
  if(NOT WIN32)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer")
  endif()
endif()

Build_Library()
if(TEST)
  Build_Tests()
endif()
if(BENCH)
  add_subdirectory(bench)
endif()
