# Runs the command-line program as a user would and checks what it prints and returns.
# Run as: cmake -DRIGG=<program> -DWORK_DIR=<folder> -DFLUKT_SOURCE_DIR=<folder> -P cli_test.cmake

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

# Runs rigg with the arguments after EXPECT_CODE and the pattern its output must match.
function(rigg_run expected_code pattern)
    execute_process(COMMAND "${RIGG}" ${ARGN}
        WORKING_DIRECTORY "${WORK_DIR}"
        RESULT_VARIABLE code
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    set(all "${out}${err}")
    if(NOT code EQUAL expected_code)
        message(FATAL_ERROR "rigg ${ARGN}: exit status ${code}, expected ${expected_code}\n${all}")
    endif()
    if(NOT all MATCHES "${pattern}")
        message(FATAL_ERROR "rigg ${ARGN}: the output does not match \"${pattern}\":\n${all}")
    endif()
    message(STATUS "rigg ${ARGN}: ok")
endfunction()

rigg_run(0 "rigg [0-9]+\\.[0-9]+\\.[0-9]+, with flukt" --version)
rigg_run(0 "rigg templates" --help)
rigg_run(2 "Usage:")
rigg_run(2 "unknown command \"frobnicate\"" frobnicate)
rigg_run(2 "rigg check does not take --overwrite" check x.jsonc --overwrite)
rigg_run(2 "rigg new needs --template" new rocket)

rigg_run(0 "rocket\\.passive_axisymmetric +version 1 +Passive axisymmetric rocket" templates)
rigg_run(0 "\"name\": \"rocket.passive_axisymmetric\"" templates --json)
rigg_run(0 "cna +1/rad +over aero\\.mach +Normal force coefficient slope" template rocket.passive_axisymmetric)
rigg_run(1 "did you mean \"rocket.passive_axisymmetric\"" template rocket.passive)

# A new design, and its check.
rigg_run(0 "Wrote 13 files from the template rocket\\.passive_axisymmetric" new rocket --template rocket.passive_axisymmetric --name "My rocket")
rigg_run(1 "these files are there already" new rocket --template rocket.passive_axisymmetric)
rigg_run(0 "rocket/vehicle.jsonc: a vehicle file\nFlukt: accepts it; the template's scenario launch sets it up\nTemplate: rocket.passive_axisymmetric, version 1 \\(Passive axisymmetric rocket\\)\nIt fits the template\\.\nSlots:\n  cna +table cna_example \\(data/cna.csv\\)"
         check rocket/vehicle.jsonc)
rigg_run(0 "a scenario flying rocket/vehicle.jsonc\nFlukt: accepts it; it ran to [0-9.]+ s \\(stop condition"
         check rocket/scenarios/launch.jsonc --run)
rigg_run(0 "\"fits\": true" check rocket/vehicle.jsonc --json --no-flukt)

# Hand edits: a comment survives Rigg's checks, and a broken layout is reported.
file(READ "${WORK_DIR}/rocket/vehicle.jsonc" vehicle)
string(REPLACE "\"cn\": \"cn_factor * cna * sin(aero.alpha_total)\"" "\"cn\": \"cna * aero.alpha_total\"" broken "${vehicle}")
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${broken}")
rigg_run(1 "It does not fit the template:\n  setup\\.models\\.aerodynamics\\.cn: the template's layout has" check rocket/vehicle.jsonc)
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${vehicle}")

# A file written by hand: Rigg says what it fits, and adopts it.
string(REGEX REPLACE ",\n+  \"extensions\": {\n    \"flukt\\.rigg\": {[^}]*}\n  }" "" by_hand "${vehicle}")
if(by_hand STREQUAL vehicle)
    message(FATAL_ERROR "could not remove the extension from the vehicle file")
endif()
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${by_hand}")
rigg_run(0 "Not made by Rigg: the vehicle has no extension flukt\\.rigg\\.\nIt fits the template rocket\\.passive_axisymmetric: rigg adopt rocket/vehicle\\.jsonc"
         check rocket/scenarios/launch.jsonc)
rigg_run(0 "rocket/vehicle\\.jsonc is now marked as made from the template rocket\\.passive_axisymmetric, version 1"
         adopt rocket/vehicle.jsonc --template rocket.passive_axisymmetric)
rigg_run(0 "It fits the template\\." check rocket/vehicle.jsonc)
file(READ "${WORK_DIR}/rocket/vehicle.jsonc" adopted)
if(NOT adopted MATCHES "// The template's slots: each names the table that fills it\\.")
    message(FATAL_ERROR "adopting lost the comments of the vehicle file")
endif()

# Flukt's own example rocket fits no template.
rigg_run(0 "It fits none of the templates Rigg knows" check "${FLUKT_SOURCE_DIR}/examples/vehicles/example_rocket/vehicle.jsonc")

# Templates of the user's own.
file(COPY "${WORK_DIR}/rocket/" DESTINATION "${WORK_DIR}/mine/rocket.copy")
file(READ "${WORK_DIR}/mine/rocket.copy/vehicle.jsonc" copy)
file(WRITE "${WORK_DIR}/mine/rocket.copy/template.jsonc" "{ \"format_version\": 1, \"kind\": \"rigg.template\", \"name\": \"rocket.copy\", \"version\": 1, \"title\": \"A copy\", \"vehicle\": \"vehicle.jsonc\", \"slots\": { \"cna\": { \"title\": \"CNA\", \"inputs\": [\"aero.mach\"] } } }")
rigg_run(0 "rocket\\.copy +version 1 +A copy \\(mine/rocket\\.copy\\)" templates --templates mine)
