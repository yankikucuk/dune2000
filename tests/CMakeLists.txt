# Each test is a small C program returning 0 on success.

# Tests that write fixture files enter this folder first (test_support.h),
# so no run, from whatever working directory, writes into the source tree.
add_compile_definitions(DUNE2000_TEST_OUTPUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/test-output")
add_executable(test_resource test_resource.c)
target_link_libraries(test_resource PRIVATE dune2000_core)
add_test(NAME resource_walker COMMAND test_resource)

add_executable(test_map_file test_map_file.c)
target_link_libraries(test_map_file PRIVATE dune2000_core)
add_test(NAME map_file COMMAND test_map_file)

add_executable(test_game_clock test_game_clock.c)
target_link_libraries(test_game_clock PRIVATE dune2000_core)
add_test(NAME game_clock COMMAND test_game_clock)

add_executable(test_tables test_tables.c)
target_link_libraries(test_tables PRIVATE dune2000_core)
add_test(NAME tables COMMAND test_tables)

add_executable(test_world test_world.c)
target_link_libraries(test_world PRIVATE dune2000_core)
add_test(NAME world COMMAND test_world)

add_executable(test_units test_units.c)
target_link_libraries(test_units PRIVATE dune2000_core)
add_test(NAME units COMMAND test_units)

add_executable(test_unit_states test_unit_states.c)
target_link_libraries(test_unit_states PRIVATE dune2000_core)
add_test(NAME unit_states COMMAND test_unit_states)

add_executable(test_terrain test_terrain.c)
target_link_libraries(test_terrain PRIVATE dune2000_core)
add_test(NAME terrain COMMAND test_terrain)

add_executable(test_buildings test_buildings.c)
target_link_libraries(test_buildings PRIVATE dune2000_core)
add_test(NAME buildings COMMAND test_buildings)

add_executable(test_economy test_economy.c)
target_link_libraries(test_economy PRIVATE dune2000_core)
add_test(NAME economy COMMAND test_economy)

add_executable(test_combat test_combat.c)
target_link_libraries(test_combat PRIVATE dune2000_core)
add_test(NAME combat COMMAND test_combat)

add_executable(test_interface test_interface.c)
target_link_libraries(test_interface PRIVATE dune2000_core)
add_test(NAME interface COMMAND test_interface)

add_executable(test_opponent test_opponent.c)
target_link_libraries(test_opponent PRIVATE dune2000_core)
add_test(NAME opponent COMMAND test_opponent)

add_executable(test_audio test_audio.c)
target_link_libraries(test_audio PRIVATE dune2000_core)
add_test(NAME audio COMMAND test_audio)

add_executable(test_campaign test_campaign.c)
target_link_libraries(test_campaign PRIVATE dune2000_core)
add_test(NAME campaign COMMAND test_campaign)

add_executable(test_special test_special.c)
target_link_libraries(test_special PRIVATE dune2000_core)
add_test(NAME special COMMAND test_special)

add_executable(test_skirmish test_skirmish.c)
target_link_libraries(test_skirmish PRIVATE dune2000_core)
add_test(NAME skirmish COMMAND test_skirmish)

add_executable(test_vqa test_vqa.c)
target_link_libraries(test_vqa PRIVATE dune2000_core)
add_test(NAME vqa COMMAND test_vqa)

add_executable(test_menu test_menu.c)
target_link_libraries(test_menu PRIVATE dune2000_core)
add_test(NAME menu COMMAND test_menu)

add_executable(test_config test_config.c)
target_link_libraries(test_config PRIVATE dune2000_core)
add_test(NAME config COMMAND test_config)

# Integration test against an installed copy; skipped (exit 77) when
# DUNE2000_DATA is not set.
add_executable(test_real_data test_real_data.c)
target_link_libraries(test_real_data PRIVATE dune2000_core)
add_test(NAME real_data COMMAND test_real_data)
set_tests_properties(real_data PROPERTIES SKIP_RETURN_CODE 77)

# The skirmish started from its page through the game's own loop, headless:
# the values of a new dune2000.cfg and 0..3 computer opponents set before
# the page opens. Skipped (exit 77) when DUNE2000_DATA is not set.
foreach(opponents defaults 0 1 2 3)
  add_test(NAME skirmish_start_${opponents} COMMAND dune2000 --self-test-skirmish ${opponents})
  set_tests_properties(skirmish_start_${opponents} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

# The in-game menu walked with the mouse and the keys over a running
# skirmish and the first campaign mission: every page (save, load, delete
# and its confirmation, the controls, abort, restart, the briefing) must
# come up with the pointer drawn and the menus' input back on. Skipped
# (exit 77) without DUNE2000_DATA, the campaign also without
# DUNE2000_MISSIONS.
foreach(game skirmish campaign)
  add_test(NAME ingame_menu_${game} COMMAND dune2000 --self-test-ingame-menu ${game})
  set_tests_properties(ingame_menu_${game} PROPERTIES SKIP_RETURN_CODE 77)
endforeach()

# The original's busy-wait holds (owner's decision 25), headless: the
# outcome speech holds the ticks until it has ended, the score's Escape
# waits out the phase pauses, the globe's reveal waits for its voices.
# Skipped (exit 77) without DUNE2000_DATA or DUNE2000_MISSIONS.
add_test(NAME busy_wait_holds COMMAND dune2000 --self-test-holds)
set_tests_properties(busy_wait_holds PROPERTIES SKIP_RETURN_CODE 77)

# The pointer and the menus' input over every shipped page, in the menu
# loop and above the game in both colour depths. Skipped (exit 77) when
# DUNE2000_DATA is not set.
add_executable(test_menu_pointer test_menu_pointer.c)
target_link_libraries(test_menu_pointer PRIVATE dune2000_core)
add_test(NAME menu_pointer COMMAND test_menu_pointer)
set_tests_properties(menu_pointer PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_render test_render.c)
target_link_libraries(test_render PRIVATE dune2000_core)
add_test(NAME render COMMAND test_render)

# Terrain classes of every shipped map against the original rule; skipped
# (exit 77) when DUNE2000_DATA is not set. DUNE2000_MISSIONS adds the
# campaign maps.
add_executable(test_real_maps test_real_maps.c)
target_link_libraries(test_real_maps PRIVATE dune2000_core)
add_test(NAME real_maps COMMAND test_real_maps)
set_tests_properties(real_maps PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_route_finder test_route_finder.c)
target_link_libraries(test_route_finder PRIVATE dune2000_core)
add_test(NAME route_finder COMMAND test_route_finder)

add_executable(test_group_move test_group_move.c)
target_link_libraries(test_group_move PRIVATE dune2000_core)
add_test(NAME group_move COMMAND test_group_move)

add_executable(test_transition test_transition.c)
target_link_libraries(test_transition PRIVATE dune2000_core)
add_test(NAME transition COMMAND test_transition)
add_executable(test_game_view test_game_view.c)
target_link_libraries(test_game_view PRIVATE dune2000_core)
add_test(NAME game_view COMMAND test_game_view)

add_executable(test_hud_overlays test_hud_overlays.c)
target_link_libraries(test_hud_overlays PRIVATE dune2000_core)
add_test(NAME hud_overlays COMMAND test_hud_overlays)

add_executable(test_shade_data test_shade_data.c)
target_link_libraries(test_shade_data PRIVATE dune2000_core)
add_test(NAME shade_data COMMAND test_shade_data)
set_tests_properties(shade_data PROPERTIES SKIP_RETURN_CODE 77)

add_executable(test_interface_save test_interface_save.c)
target_link_libraries(test_interface_save PRIVATE dune2000_core)
add_test(NAME interface_save COMMAND test_interface_save)

add_executable(test_upgrade_page test_upgrade_page.c)
target_link_libraries(test_upgrade_page PRIVATE dune2000_core)
add_test(NAME upgrade_page COMMAND test_upgrade_page)

add_executable(test_sidebar_clicks test_sidebar_clicks.c)
target_link_libraries(test_sidebar_clicks PRIVATE dune2000_core)
add_test(NAME sidebar_clicks COMMAND test_sidebar_clicks)

add_executable(test_order_generators test_order_generators.c)
target_link_libraries(test_order_generators PRIVATE dune2000_core)
add_test(NAME order_generators COMMAND test_order_generators)

add_executable(test_selection test_selection.c)
target_link_libraries(test_selection PRIVATE dune2000_core)
add_test(NAME selection COMMAND test_selection)

add_executable(test_input_pass test_input_pass.c)
target_link_libraries(test_input_pass PRIVATE dune2000_core)
add_test(NAME input_pass COMMAND test_input_pass)

add_executable(test_menu_widgets test_menu_widgets.c)
target_link_libraries(test_menu_widgets PRIVATE dune2000_core)
add_test(NAME menu_widgets COMMAND test_menu_widgets)
