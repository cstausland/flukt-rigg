cmake_minimum_required(VERSION 3.25)

project(rigg
    VERSION 0.1.0
    DESCRIPTION "Rigg, a tool that sets up Flukt simulations from templates"
    LANGUAGES C CXX)

option(RIGG_BUILD_TESTS "Build the tests" ${PROJECT_IS_TOP_LEVEL})
option(RIGG_BUILD_CLI "Build the command-line program" ${PROJECT_IS_TOP_LEVEL})
option(RIGG_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(RIGG_INSTALL "Install the command-line program" ${PROJECT_IS_TOP_LEVEL})

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

include(cmake/RiggOptions.cmake)
include(cmake/Flukt.cmake)

add_library(rigg_doctest INTERFACE)
target_include_directories(rigg_doctest SYSTEM INTERFACE "${PROJECT_SOURCE_DIR}/third_party/doctest/include")

# The built-in templates, compiled into the library (templates/, docs/templates.md).
set(RIGG_GENERATED_DIR "${PROJECT_BINARY_DIR}/generated")
file(GLOB_RECURSE RIGG_TEMPLATE_FILES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/templates/*")
add_custom_command(
    OUTPUT "${RIGG_GENERATED_DIR}/builtin_templates.cpp"
    COMMAND "${CMAKE_COMMAND}"
        "-DTEMPLATES_DIR=${PROJECT_SOURCE_DIR}/templates"
        "-DOUTPUT=${RIGG_GENERATED_DIR}/builtin_templates.cpp"
        -P "${PROJECT_SOURCE_DIR}/cmake/EmbedTemplates.cmake"
    DEPENDS ${RIGG_TEMPLATE_FILES} "${PROJECT_SOURCE_DIR}/cmake/EmbedTemplates.cmake"
    COMMENT "Embedding the built-in templates"
    VERBATIM)
configure_file(cmake/rigg_version.hpp.in "${RIGG_GENERATED_DIR}/rigg_version.hpp" @ONLY)

# The library.
file(GLOB_RECURSE RIGG_SOURCES CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/*.cpp")
file(GLOB_RECURSE RIGG_HEADERS CONFIGURE_DEPENDS
    "${PROJECT_SOURCE_DIR}/include/rigg/*.hpp"
    "${PROJECT_SOURCE_DIR}/src/*.hpp")
add_library(rigg STATIC ${RIGG_SOURCES} ${RIGG_HEADERS} "${RIGG_GENERATED_DIR}/builtin_templates.cpp")
add_library(rigg::rigg ALIAS rigg)
target_compile_features(rigg PUBLIC cxx_std_20)
target_include_directories(rigg
    PUBLIC "$<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>"
    PRIVATE "${PROJECT_SOURCE_DIR}/src" "${RIGG_GENERATED_DIR}")
target_link_libraries(rigg PUBLIC flukt::flukt)
set_target_properties(rigg PROPERTIES POSITION_INDEPENDENT_CODE ON)
rigg_target_options(rigg)

# The program before the tests, which run it too.
if(RIGG_BUILD_CLI)
    add_subdirectory(apps)
endif()
if(RIGG_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(RIGG_INSTALL AND TARGET rigg_cli)
    install(TARGETS rigg_cli RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION "${CMAKE_INSTALL_DATADIR}/rigg")
endif()
