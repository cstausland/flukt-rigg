# Flukt, which Rigg uses to check and run the files it writes.
#
# Flukt has no release yet, so Rigg pins a commit of its main branch (docs/building.md). To
# build against another copy, such as a local checkout, set FETCHCONTENT_SOURCE_DIR_FLUKT to
# its folder; CMakeUserPresets.json is a good place for that.

set(RIGG_FLUKT_REPOSITORY "https://github.com/cstausland/FRIBS2.git"
    CACHE STRING "Where Flukt is fetched from")
# The commit Rigg is built and tested against. Change it in one place: here.
set(RIGG_FLUKT_COMMIT "3068fa3166ca9129bcb8fe74f80211a4c9223cd0"
    CACHE STRING "The Flukt commit Rigg is built against")

# Only Flukt's library: no tests, programs, bindings or installation of its own.
set(FLUKT_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_BENCHMARKS OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_PYTHON OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_FMU OFF CACHE BOOL "" FORCE)
set(FLUKT_BUILD_C_API OFF CACHE BOOL "" FORCE)
set(FLUKT_INSTALL OFF CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(flukt
    GIT_REPOSITORY "${RIGG_FLUKT_REPOSITORY}"
    GIT_TAG "${RIGG_FLUKT_COMMIT}"
    GIT_SHALLOW FALSE
    SYSTEM)
FetchContent_MakeAvailable(flukt)

if(NOT TARGET flukt::flukt)
    message(FATAL_ERROR "Flukt did not provide the target flukt::flukt")
endif()
