add_executable(arena_bench bench.c)
target_include_directories(arena_bench PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(arena_bench arena_static)

# Keep the compiler from optimizing malloc and free calls away
if(NOT MSVC)
  target_compile_options(arena_bench PRIVATE -fno-builtin)
endif()
