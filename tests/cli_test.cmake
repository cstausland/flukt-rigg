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

rigg_run(0 "rocket\\.passive_axisymmetric +version 2 +Passive axisymmetric rocket" templates)
rigg_run(0 "\"name\": \"rocket.passive_axisymmetric\"" templates --json)
rigg_run(0 "cna +1/rad +over aero\\.mach +Normal force coefficient slope" template rocket.passive_axisymmetric)
rigg_run(0 "Starting files: 14,.*Methods \\(docs/methods\\.md\\):\n  barrowman +Barrowman's method, for cna, xcp, cmq, clp and cld"
         template rocket.passive_axisymmetric)
rigg_run(1 "did you mean \"rocket.passive_axisymmetric\"" template rocket.passive)

# A new design, and its check.
rigg_run(0 "Wrote 14 files from the template rocket\\.passive_axisymmetric" new rocket --template rocket.passive_axisymmetric --name "My rocket")
rigg_run(1 "these files are there already" new rocket --template rocket.passive_axisymmetric)
rigg_run(0 "rocket/vehicle.jsonc: a vehicle file\nFlukt: accepts it; the template's scenario launch sets it up\nTemplate: rocket.passive_axisymmetric, version 2 \\(Passive axisymmetric rocket\\)\nIt fits the template\\.\nSlots:\n  cna +table cna_example \\(data/cna.csv\\)"
         check rocket/vehicle.jsonc)
rigg_run(0 "a scenario flying rocket/vehicle.jsonc\nFlukt: accepts it; it ran to [0-9.]+ s \\(stop condition"
         check rocket/scenarios/launch.jsonc --run)
rigg_run(0 "\"fits\": true" check rocket/vehicle.jsonc --json --no-flukt)
rigg_run(0 "Warnings:\n  thrust_ends +ok: the thrust ends at zero, at 3\\.6 s\n.*  rail_exit_speed +ok: the rocket leaves the rail at [0-9.]+ m/s"
         check rocket/scenarios/launch.jsonc --run)

# Tables in other conventions, and slots filled in the setup and in phases.
file(WRITE "${WORK_DIR}/tunnel.csv" "# CNa per degree, on a 200 cm^2 reference\nMach,CNa\n0,0.215\n0.4,0.218\n0.8,0.23\n")
rigg_run(0 "Imported the table cna_tunnel for the slot cna: 3 points, aero\\.mach from 0 to 0\\.8, in the vehicle file\\.\n  converted: values from 1/deg to 1/rad\n  converted: reference area 0\\.02 m\\^2 to 0\\.0177 m\\^2\nFilled the slot cna with cna_tunnel at setup\\.variables\\.cna\\.\nChanged the envelope aero\\.mach: max 2 to 0\\.8, where the table cna_tunnel ends\\."
         import rocket/vehicle.jsonc tunnel.csv --slot cna --unit 1/deg --reference-area "200 cm^2" --fill)
rigg_run(0 "Filled the slot cd with cd_example at profiles\\.ballistic\\.phases\\[2\\]\\.variables\\.cd\\.\nFilled the slot cd with cd_example at profiles\\.nominal\\.phases\\[2\\]\\.variables\\.cd\\."
         fill rocket/vehicle.jsonc cd cd_example --phase coast)
rigg_run(0 "Removed the filling of the slot cd at profiles\\.nominal\\.phases\\[2\\]\\.variables\\.cd: the setup's holds there\\."
         fill rocket/vehicle.jsonc cd --reset --phase coast --profile nominal)
rigg_run(0 "Filled the slot cmq with -160" fill rocket/vehicle.jsonc cmq -160)
rigg_run(2 "--phase, --profile and --mode say where --fill fills the slot" import rocket/vehicle.jsonc tunnel.csv --slot cna --phase coast)
rigg_run(2 "rigg import needs --slot" import rocket/vehicle.jsonc tunnel.csv)
rigg_run(1 "has no slot \"cnaa\"; did you mean \"cna\"" fill rocket/vehicle.jsonc cnaa 1)
rigg_run(0 "It fits the template\\.\nSlots:\n  cna +table cna_tunnel\n  xcp +table xcp_example \\(data/xcp\\.csv\\)\n  cmq +a number\n  cnq +the variable cnq_estimate\n  clp"
         check rocket/vehicle.jsonc)

# Hand edits: a comment survives Rigg's checks, and a broken layout is reported.
file(READ "${WORK_DIR}/rocket/vehicle.jsonc" vehicle)
string(REPLACE "\"cn\": \"cn_factor * cna * aero.alpha_total\"" "\"cn\": \"cna * sin(aero.alpha_total)\"" broken "${vehicle}")
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${broken}")
rigg_run(1 "It does not fit the template:\n  setup\\.models\\.aerodynamics\\.cn: the template's layout has" check rocket/vehicle.jsonc)

# A file made with version 1 of the template is updated to the latest.
string(REPLACE "\"cn\": \"cn_factor * cna * aero.alpha_total\"" "\"cn\": \"cn_factor * cna * sin(aero.alpha_total)\"" old "${vehicle}")
string(REPLACE "\"version\": 2 }" "\"version\": 1 }" old "${old}")
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${old}")
rigg_run(1 "made with version 1 of the template, which is now at version 2: rigg update rocket/vehicle\\.jsonc updates it"
         check rocket/vehicle.jsonc --no-flukt)
rigg_run(0 "Updated rocket/vehicle\\.jsonc from version 1 to version 2 of its template:\n  version 2: The normal force is linear in the angle of attack.*\n  changed setup\\.models\\.aerodynamics\\.cn"
         update rocket/vehicle.jsonc)
rigg_run(1 "there is nothing to update" update rocket/vehicle.jsonc)
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${vehicle}")

# A file written by hand: Rigg says what it fits, and adopts it.
string(REGEX REPLACE ",\n+  \"extensions\": {\n    \"flukt\\.rigg\": {[^}]*}\n  }" "" by_hand "${vehicle}")
if(by_hand STREQUAL vehicle)
    message(FATAL_ERROR "could not remove the extension from the vehicle file")
endif()
file(WRITE "${WORK_DIR}/rocket/vehicle.jsonc" "${by_hand}")
rigg_run(0 "Not made by Rigg: the vehicle has no extension flukt\\.rigg\\.\nIt fits the template rocket\\.passive_axisymmetric: rigg adopt rocket/vehicle\\.jsonc"
         check rocket/scenarios/launch.jsonc)
rigg_run(0 "rocket/vehicle\\.jsonc is now marked as made from the template rocket\\.passive_axisymmetric, version 2"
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

# The methods: the example inputs, and the slots generated from them.
rigg_run(0 "Wrote 14 files" new methods --template rocket.passive_axisymmetric)
rigg_run(0 "has no inputs for the methods: rigg inputs methods/vehicle\\.jsonc --example writes an example" inputs methods/vehicle.jsonc)
rigg_run(0 "Wrote the template's example inputs into methods/vehicle\\.jsonc\\.\nWrote methods/motors/example\\.eng\\."
         inputs methods/vehicle.jsonc --example)
rigg_run(0 "The rocket: 1\\.85 m long, 0\\.15 m across; 2 parts of the body, 1 fin set, 4 masses inside\\." inputs methods/vehicle.jsonc)
rigg_run(0 "Methods:\n  barrowman +Barrowman's method \\(cna, xcp, cmq, clp, cld\\): ready" inputs methods/vehicle.jsonc)
rigg_run(2 "rigg generate does not take --example" generate methods/vehicle.jsonc --example)
rigg_run(0 "Ran barrowman, drag, components and motor on the inputs of methods/vehicle\\.jsonc\\.\nWrote the variables cna_barrowman, xcp_barrowman"
         generate methods/vehicle.jsonc)
rigg_run(0 "Nothing changed" generate methods/vehicle.jsonc --method barrowman,motor)
rigg_run(0 "Made by rigg generate:\n  barrowman   up to date\n  drag        up to date" check methods/scenarios/launch.jsonc --run)
