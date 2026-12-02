# The Python package flukt_rigg: the module _flukt_rigg, with Rigg and Flukt's library linked in,
# and the Python files around it (docs/python.md).

set(PYBIND11_FINDPYTHON ON)
# pybind11 from the Python environment (pip install of the package brings it), else downloaded.
find_package(pybind11 3 CONFIG QUIET)
if(NOT pybind11_FOUND)
    include(FetchContent)
    FetchContent_Declare(pybind11
        GIT_REPOSITORY https://github.com/pybind/pybind11.git
        GIT_TAG v3.1.0
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(pybind11)
endif()

pybind11_add_module(_flukt_rigg module.cpp)
target_link_libraries(_flukt_rigg PRIVATE rigg)
rigg_target_options(_flukt_rigg)

# The package in one folder of the build: <build>/python/flukt_rigg/{__init__.py, _flukt_rigg.*}.
set(RIGG_PYTHON_PACKAGE_DIR "${PROJECT_BINARY_DIR}/python/flukt_rigg")
set_target_properties(_flukt_rigg PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "$<1:${RIGG_PYTHON_PACKAGE_DIR}>"
    RUNTIME_OUTPUT_DIRECTORY "$<1:${RIGG_PYTHON_PACKAGE_DIR}>")
set(RIGG_PYTHON_SOURCES __init__.py __main__.py)
foreach(file IN LISTS RIGG_PYTHON_SOURCES)
    add_custom_command(TARGET _flukt_rigg POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/flukt_rigg/${file}" "${RIGG_PYTHON_PACKAGE_DIR}/${file}"
        VERBATIM)
endforeach()

# Installed by pip (scikit-build-core): the package; the program rigg among the environment's
# programs; and the licences of Flukt and its third-party code, which the module contains.
if(SKBUILD)
    install(TARGETS _flukt_rigg LIBRARY DESTINATION flukt_rigg RUNTIME DESTINATION flukt_rigg)
    foreach(file IN LISTS RIGG_PYTHON_SOURCES)
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/flukt_rigg/${file}" DESTINATION flukt_rigg)
    endforeach()
    if(TARGET rigg_cli)
        install(TARGETS rigg_cli RUNTIME DESTINATION "${SKBUILD_SCRIPTS_DIR}")
    endif()
    install(FILES "${flukt_SOURCE_DIR}/LICENSE" DESTINATION "${SKBUILD_METADATA_DIR}/licenses/flukt" RENAME LICENSE)
    install(FILES "${flukt_SOURCE_DIR}/third_party/json/LICENSE.MIT"
        DESTINATION "${SKBUILD_METADATA_DIR}/licenses/flukt/third_party/json")
    install(FILES "${flukt_SOURCE_DIR}/third_party/lua/LICENSE"
        DESTINATION "${SKBUILD_METADATA_DIR}/licenses/flukt/third_party/lua")
    install(FILES "${flukt_SOURCE_DIR}/third_party/erfa/LICENSE"
        DESTINATION "${SKBUILD_METADATA_DIR}/licenses/flukt/third_party/erfa")
endif()

if(RIGG_BUILD_TESTS)
    add_test(NAME python
        COMMAND "${Python_EXECUTABLE}" -m pytest -q "${PROJECT_SOURCE_DIR}/tests/python"
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    set_tests_properties(python PROPERTIES ENVIRONMENT "PYTHONPATH=${PROJECT_BINARY_DIR}/python")
endif()
