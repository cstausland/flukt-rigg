# The JavaScript module, for the browser and Node.js (docs/javascript.md):
# - rigg.js and rigg.wasm: an ES module (import createRigg from "./rigg.js"), with its
#   TypeScript definitions in rigg.d.ts;
# - rigg-single.js: a classic script with the WebAssembly embedded, which defines the global
#   function createRigg; for pages that are opened from the disk, where browsers do not let a
#   script load a separate .wasm file.
# The folder <build>/web is the npm package flukt-rigg: these, package.json, the README and the
# licences.
set(RIGG_WASM_OPTIONS
    -lembind -fwasm-exceptions -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB
    -sMODULARIZE=1 -sEXPORT_NAME=createRigg -sENVIRONMENT=web,worker,node)
set(RIGG_WEB_DIR "${PROJECT_BINARY_DIR}/web")

add_executable(rigg_wasm rigg_wasm.cpp)
target_link_libraries(rigg_wasm PRIVATE rigg)
# --emit-tsd writes rigg.d.ts next to rigg.js; it runs the module under Node.js while linking.
target_link_options(rigg_wasm PRIVATE ${RIGG_WASM_OPTIONS} -sEXPORT_ES6=1 --emit-tsd rigg.d.ts)
set_target_properties(rigg_wasm PROPERTIES OUTPUT_NAME rigg RUNTIME_OUTPUT_DIRECTORY "${RIGG_WEB_DIR}")
rigg_target_options(rigg_wasm)

add_executable(rigg_wasm_single rigg_wasm.cpp)
target_link_libraries(rigg_wasm_single PRIVATE rigg)
# No eval or new Function, which pages with a strict content security policy forbid.
target_link_options(rigg_wasm_single PRIVATE ${RIGG_WASM_OPTIONS} -sSINGLE_FILE=1 -sDYNAMIC_EXECUTION=0)
set_target_properties(rigg_wasm_single PROPERTIES OUTPUT_NAME rigg-single RUNTIME_OUTPUT_DIRECTORY "${RIGG_WEB_DIR}")
rigg_target_options(rigg_wasm_single)

# The rest of the npm package.
configure_file(package.json.in "${RIGG_WEB_DIR}/package.json" @ONLY)
configure_file(README.md "${RIGG_WEB_DIR}/README.md" COPYONLY)
configure_file("${PROJECT_SOURCE_DIR}/LICENSE" "${RIGG_WEB_DIR}/LICENSE" COPYONLY)
configure_file("${flukt_SOURCE_DIR}/LICENSE" "${RIGG_WEB_DIR}/licenses/flukt/LICENSE" COPYONLY)
configure_file("${flukt_SOURCE_DIR}/third_party/json/LICENSE.MIT" "${RIGG_WEB_DIR}/licenses/flukt/third_party/json/LICENSE.MIT" COPYONLY)
configure_file("${flukt_SOURCE_DIR}/third_party/lua/LICENSE" "${RIGG_WEB_DIR}/licenses/flukt/third_party/lua/LICENSE" COPYONLY)
configure_file("${flukt_SOURCE_DIR}/third_party/erfa/LICENSE" "${RIGG_WEB_DIR}/licenses/flukt/third_party/erfa/LICENSE" COPYONLY)

if(RIGG_BUILD_TESTS)
    # Node.js runs the tests of the JavaScript interface; Emscripten's toolchain names it as the
    # emulator for its programs.
    list(GET CMAKE_CROSSCOMPILING_EMULATOR 0 RIGG_NODE)
    add_test(NAME javascript
        COMMAND "${RIGG_NODE}" "${PROJECT_SOURCE_DIR}/tests/wasm/test_rigg.mjs" "${RIGG_WEB_DIR}")
endif()
