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

# The aircraft: sums of terms, and tables of several inputs in other units and signs.
rigg_run(0 "aircraft\\.tables +version 1 +Aircraft from tables" templates)
rigg_run(0 "Wrote 7 files from the template aircraft\\.tables" new jet --template aircraft.tables)
rigg_run(0 "  c_lift +a sum of 6 terms\n      lift_basic: a table in data/lift_basic\\.csv\n      lift_flaps: a table written in place\n.*      q_hat [*] lift_q: a number"
         check jet/vehicle.jsonc)
file(WRITE "${WORK_DIR}/cl_tunnel.csv" "mach\\alpha,-10,0,10,20\n0,-0.8,0.1,1.0,1.3\n0.6,-0.9,0.1,1.1,1.4\n")
rigg_run(0 "Imported the table cl_tunnel for the term cl_tunnel of c_lift: 8 points, aero\\.mach from 0 to 0\\.6 and aero\\.alpha from -0\\.174533 to 0\\.349066, in the vehicle file\\.\n  converted: aero\\.alpha from deg to rad\nAdded the term cl_tunnel to the sum c_lift at setup\\.variables\\.c_lift\\."
         import jet/vehicle.jsonc cl_tunnel.csv --slot c_lift --inputs aero.mach,alpha --input-unit alpha=deg --fill)
file(WRITE "${WORK_DIR}/clda.csv" "mach,clda\n0,-0.0022\n0.8,-0.0018\n")
rigg_run(0 "Imported the table clda for the term aileron [*] clda of c_roll: 2 points, aero\\.mach from 0 to 0\\.8, in the vehicle file\\.\n  converted: aileron the other way round\n  converted: values from 1/deg to 1/rad\n  converted: reference span 9\\.5 m to 10 m"
         import jet/vehicle.jsonc clda.csv --slot c_roll --factor aileron --negate aileron --unit 1/deg --reference-span "9.5 m" --fill)
rigg_run(0 "  c_roll +a sum of 6 terms\n.*      aileron [*] clda: a table written in place" check jet/vehicle.jsonc)
rigg_run(1 "give each input's unit by name, such as alpha=deg" import jet/vehicle.jsonc cl_tunnel.csv --slot c_lift --inputs aero.mach,alpha --input-unit deg --id cl2)
rigg_run(2 "--input-unit takes a unit, or <input>=<unit> for each input, not \"alpha=\"" import jet/vehicle.jsonc cl_tunnel.csv --slot c_lift --input-unit alpha=)
# A grid whose corner cell names its inputs, and a number with its unit.
file(WRITE "${WORK_DIR}/roll_beta.csv" "beta\\alpha,0,10\n-5,0.002,0.003\n5,-0.002,-0.003\n")
rigg_run(0 "Imported the table roll_beta_table for the term roll_beta_table of c_roll: 4 points, aero\\.beta from -0\\.0872665 to 0\\.0872665 and aero\\.alpha from 0 to 0\\.174533, in the vehicle file\\.\n  converted: aero\\.beta from deg to rad\n  converted: aero\\.alpha from deg to rad"
         import jet/vehicle.jsonc roll_beta.csv --slot c_roll --input-unit alpha=deg,beta=deg --id roll_beta_table)
rigg_run(0 "Filled the slot reference_span with 32\\.8 ft at setup\\.models\\.aerodynamics\\.reference_span\\." fill jet/vehicle.jsonc reference_span "32.8 ft")
rigg_run(1 "the slot reference_span: " fill jet/vehicle.jsonc reference_span "32.8 kg")
rigg_run(0 "a scenario flying jet/vehicle\\.jsonc\nFlukt: accepts it; it ran to 120 s" check jet/scenarios/level_flight.jsonc --run)

# The propeller aircraft: members of a list, added and taken out.
rigg_run(0 "aircraft\\.propeller +version 1 +Propeller aircraft from tables" templates)
rigg_run(0 "Contact points [(]rigg add <vehicle file> contact <name>, and rigg remove[)].*  --kind wheel [(]the default[)].*  --choose brake=<choice>: The brake it has, none, left or right [(]none by default[)]"
         template aircraft.propeller)
rigg_run(0 "Wrote 9 files from the template aircraft\\.propeller" new prop --template aircraft.propeller)
rigg_run(0 "Members of the template's lists: left_main [(]wheel[)], nose [(]wheel[)], right_main [(]wheel[)], tail_skid [(]skid[)]" check prop/vehicle.jsonc --no-flukt)
rigg_run(0 "Added the contact left_tip, a skid, to prop/vehicle\\.jsonc\\.\nIts slots, which rigg fill fills: left_tip_station, .* and left_tip_friction\\."
         add prop/vehicle.jsonc contact left_tip --kind skid)
rigg_run(0 "Added the contact tail_wheel, a wheel" add prop/vehicle.jsonc contact tail_wheel --choose brake=right,retracts=yes)
rigg_run(0 "\"kind\": \"wheel\"" add prop/vehicle.jsonc contact spare --json)
# A list option given twice adds to the list; another option given twice is an error.
rigg_run(0 "Added the contact left_float, a wheel" add prop/vehicle.jsonc contact left_float --choose brake=left --choose retracts=yes)
file(READ "${WORK_DIR}/prop/vehicle.jsonc" added)
if(NOT added MATCHES "\"left_float\": {[^}]*\"stiffness\": \"left_float_stiffness [*] gear_down\"[^}]*\"brake\": \"brake_left\"")
    message(FATAL_ERROR "rigg add did not make both choices given with --choose:\n${added}")
endif()
rigg_run(0 "Removed the contact left_float" remove prop/vehicle.jsonc contact left_float)
rigg_run(2 "--kind is given twice" add prop/vehicle.jsonc contact x --kind skid --kind wheel)
rigg_run(1 "has a contact called nose already" add prop/vehicle.jsonc contact nose)
rigg_run(1 "has no choice \"both\"; its choices are none, left and right" add prop/vehicle.jsonc contact x --choose brake=both)
rigg_run(2 "--choose takes <option>=<choice>, such as brake=left; not \"brake\"" add prop/vehicle.jsonc contact x --choose brake)
rigg_run(1 "has no list of wings; its lists are of contacts" add prop/vehicle.jsonc wing x)
rigg_run(0 "Removed the contact left_tip, a skid, from prop/vehicle\\.jsonc: 8 places, with its slots\\." remove prop/vehicle.jsonc contact left_tip)
rigg_run(0 "Removed the contact tail_wheel" remove prop/vehicle.jsonc contact tail_wheel)
rigg_run(0 "\"places\"" remove prop/vehicle.jsonc contact spare --json)
rigg_run(1 "has no contact called left_tip; its contacts are left_main, nose, right_main and tail_skid" remove prop/vehicle.jsonc contact left_tip)
rigg_run(0 "a scenario flying prop/vehicle\\.jsonc\nFlukt: accepts it; it ran to 21\\.[0-9]+ s [(]phase 'climb' ended the run[)]" check prop/scenarios/takeoff.jsonc --run)
# The file is as it was: the comments that adding wrote went with what was taken out.
file(READ "${WORK_DIR}/prop/vehicle.jsonc" after)
if(after MATCHES "[(]rigg add contact[)]|'s slots\n|left_tip|tail_wheel|spare|left_float")
    message(FATAL_ERROR "rigg remove left something of what rigg add wrote:\n${after}")
endif()

# The guided launcher: stages, a list whose members have places in several objects and phases in
# the profiles.
rigg_run(0 "rocket\\.guided +version 1 +Guided launcher" templates)
rigg_run(0 "Stages [(]rigg add <vehicle file> stage <name>, and rigg remove[)].*  Its phases: <name>_ignition, <name>_burn, <name>_coast and <name>_separation, in the profiles ascent and ascent_3dof, before orbit"
         template rocket.guided)
rigg_run(0 "Wrote 13 files from the template rocket\\.guided" new launcher --template rocket.guided)
file(READ "${WORK_DIR}/launcher/vehicle.jsonc" launcher_before)
rigg_run(0 "Members of the template's lists: first [(]stage[)], second [(]stage[)]" check launcher/vehicle.jsonc --no-flukt)
rigg_run(0 "Added the stage third, a stage, to launcher/vehicle\\.jsonc\\.\nIts slots, which rigg fill fills: third_dry_mass, .* and third_fall_drag\\."
         add launcher/vehicle.jsonc stage third)
rigg_run(0 "Flukt: accepts it; the template's scenario orbit sets it up.*It fits the template\\.\nMembers of the template's lists: first [(]stage[)], second [(]stage[)], third [(]stage[)]"
         check launcher/vehicle.jsonc)
rigg_run(0 "Removed the stage third, a stage, from launcher/vehicle\\.jsonc: 39 places, with its slots\\." remove launcher/vehicle.jsonc stage third)
file(READ "${WORK_DIR}/launcher/vehicle.jsonc" launcher_after)
if(NOT launcher_after STREQUAL launcher_before)
    message(FATAL_ERROR "rigg remove stage did not give back the vehicle file as it was before rigg add stage")
endif()
rigg_run(0 "a scenario flying launcher/vehicle\\.jsonc\nFlukt: accepts it; it ran to 600 s [(]stop condition" check launcher/scenarios/orbit_3dof.jsonc --run)

# The sounding balloon, and a sounding put into its scenario's wind and air.
rigg_run(0 "aerostat\\.balloon +version 1 +Sounding balloon" templates)
rigg_run(0 "Wrote 4 files from the template aerostat\\.balloon" new balloon --template aerostat.balloon)
file(WRITE "${WORK_DIR}/day.csv" "PRES,HGHT,TEMP,DRCT,SKNT\nhPa,m,C,deg,knot\n985.0,200,15.0,270,10\n900.0,1000,10.0,180,20\n500.0,5600,-20.0,225,40\n260.0,10000,-50.0,250,60\n120.0,15000,-56.5,250,60\n")
rigg_run(0 "Imported the sounding day: the wind and the air at 5 heights, from 200 m to 15000 m\\.\n  read: height from \"HGHT\", pressure from \"PRES\", temperature from \"TEMP\", speed from \"SKNT\", direction from \"DRCT\"\n  converted: the pressure from hPa to Pa\n.*Wrote the tables data/day_pressure\\.csv and data/day_temperature\\.csv beside it\\.\nChanged the scenario: the atmosphere, us1976 before, is Flukt's custom atmosphere now"
         import balloon/scenarios/flight.jsonc day.csv)
rigg_run(2 "--column takes <quantity>=<name>, separated by commas, not \"HGHT\"" import balloon/scenarios/flight.jsonc day.csv --column HGHT)
rigg_run(1 "a sounding has no quantity \"hight\"; did you mean \"height\"" import balloon/scenarios/flight.jsonc day.csv --column hight=HGHT)
rigg_run(2 "rigg import needs --slot" import balloon/vehicle.jsonc day.csv)
rigg_run(0 "a scenario flying balloon/vehicle\\.jsonc\nFlukt: accepts it.*ascent_rate +ok: the balloon rises at [0-9.]+ m/s on average"
         check balloon/scenarios/flight.jsonc --run)
