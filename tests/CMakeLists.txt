# In WebAssembly, the tests are those of the JavaScript interface (bindings/wasm).
if(EMSCRIPTEN)
    return()
endif()

file(GLOB RIGG_TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/unit/*.cpp")

add_executable(rigg_tests ${RIGG_TEST_SOURCES})
target_link_libraries(rigg_tests PRIVATE rigg rigg_doctest)
# The library's own headers too, to test its methods directly (src/rocket.hpp).
target_include_directories(rigg_tests PRIVATE "${PROJECT_SOURCE_DIR}/src")
rigg_target_options(rigg_tests)
target_compile_definitions(rigg_tests PRIVATE
    RIGG_SOURCE_DIR="${PROJECT_SOURCE_DIR}"
    RIGG_FLUKT_SOURCE_DIR="${flukt_SOURCE_DIR}"
    RIGG_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}")

add_test(NAME unit COMMAND rigg_tests)

# The command-line program, run as a user would, in a folder of its own.
if(TARGET rigg_cli)
    add_test(NAME cli
        COMMAND "${CMAKE_COMMAND}"
            "-DRIGG=$<TARGET_FILE:rigg_cli>"
            "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/cli"
            "-DFLUKT_SOURCE_DIR=${flukt_SOURCE_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cli_test.cmake")
endif()
