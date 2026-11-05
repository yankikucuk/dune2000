# Each test is a small C program returning 0 on success.
add_executable(test_resource test_resource.c)
target_link_libraries(test_resource PRIVATE dune2000_core)
add_test(NAME resource_walker COMMAND test_resource)

add_executable(test_map_file test_map_file.c)
target_link_libraries(test_map_file PRIVATE dune2000_core)
add_test(NAME map_file COMMAND test_map_file)

add_executable(test_game_clock test_game_clock.c)
target_link_libraries(test_game_clock PRIVATE dune2000_core)
add_test(NAME game_clock COMMAND test_game_clock)
