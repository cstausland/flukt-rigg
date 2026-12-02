# Flukt, which Rigg uses to check and run the files it writes.
#
# Rigg is built against a release of Flukt, fetched from its public repository
# (docs/building.md). To build against another copy, such as a local checkout, set
# FETCHCONTENT_SOURCE_DIR_FLUKT to its folder; CMakeUserPresets.json is a good place for that.

set(RIGG_FLUKT_REPOSITORY "https://github.com/cstausland/flukt.git"
    CACHE STRING "Where Flukt is fetched from")
# The release Rigg is built and tested against: a tag of Flukt's repository, or a branch or a
# commit to try another. Change it in one place: here.
set(RIGG_FLUKT_VERSION "v0.1.0"
    CACHE STRING "The Flukt release (tag), branch or commit Rigg is built against")

# Only Flukt's library: no tests, programs, bindings or installation of its own.
set(FLUKT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_FMU OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_C_API OFF CACHE BOOL "" FORCE)
set(FLUKT_INSTALL OFF CACHE BOOL "" FORCE)

include(FetchContent)
# Only what Rigg uses of Flukt is built: not its JavaScript module and demonstration, which it
# adds in WebAssembly builds. CMake 3.28 and newer can leave them out.
set(RIGG_FLUKT_EXCLUDE)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.28)
    set(RIGG_FLUKT_EXCLUDE EXCLUDE_FROM_ALL)
endif()
FetchContent_Declare(flukt
    GIT_REPOSITORY "${RIGG_FLUKT_REPOSITORY}"
    GIT_TAG "${RIGG_FLUKT_VERSION}"
    GIT_SHALLOW FALSE
    SYSTEM
    ${RIGG_FLUKT_EXCLUDE})
FetchContent_MakeAvailable(flukt)

if(NOT TARGET flukt::flukt)
    message(FATAL_ERROR "Flukt did not provide the target flukt::flukt")
endif()
