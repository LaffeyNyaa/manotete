add_executable(
    mano_format
    src/main.c
    src/run.c
    src/pool.c
    src/outcome.c
    src/targets.c
    src/blank.c
    src/blank_c.c
    src/blank_cmake.c
    src/json.c
    src/process.c
    src/text.c)

target_include_directories(mano_format
                           PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
