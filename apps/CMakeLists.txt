add_executable(rigg_cli rigg_cli.cpp)
set_target_properties(rigg_cli PROPERTIES OUTPUT_NAME rigg)
target_link_libraries(rigg_cli PRIVATE rigg)
rigg_target_options(rigg_cli)
