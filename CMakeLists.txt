cmake_minimum_required(VERSION 3.25)
project(dune2000 VERSION 0.1.0 LANGUAGES C)

# Dune 2000 rewrite: C17 core, software renderer, SDL3 platform layer.
# See README.md and docs/adr/ for the decisions behind this layout.

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(DUNE2000_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

include(cmake/sdl3.cmake)

# Core and data modules contain no platform code and are linked into the
# game and into the tests.
add_library(dune2000_core STATIC
  src/core/game_clock.c
  src/core/map.c
  src/core/trig.c
  src/core/side.c
  src/core/credits.c
  src/core/shroud.c
  src/core/radar.c
  src/core/particles.c
  src/core/specials.c
  src/core/explosion.c
  src/core/bullet.c
  src/core/world.c
  src/core/movement.c
  src/core/route_finder.c
  src/core/unit.c
  src/core/building.c
  src/core/production.c
  src/core/delivery.c
  src/core/transport.c
  src/core/combat.c
  src/core/orders.c
  src/core/order_generators.c
  src/core/opponent.c
  src/core/campaign.c
  src/core/save_game.c
  src/core/skirmish.c
  src/difftest/scenario.c
  src/difftest/state_dump.c
  src/difftest/scripted_input.c
  src/data/palette.c
  src/data/resource.c
  src/data/map_file.c
  src/data/file_bytes.c
  src/data/templates.c
  src/data/game_tables.c
  src/data/mission_file.c
  src/data/uib.c
  src/data/sprites.c
  src/data/game_data.c
  src/data/ui_resource.c
  src/data/font.c
  src/data/aud.c
  src/data/sound_rs.c
  src/data/vqa.c
  src/core/sound.c
  src/audio/audio.c
  src/render/framebuffer.c
  src/render/image_blit.c
  src/render/map_view.c
  src/render/shade.c
  src/interface/interface.c
  src/interface/selection.c
  src/interface/interface_save.c
  src/interface/hud.c
  src/interface/game_view.c
  src/interface/tooltip.c
  src/interface/menu.c
  src/interface/menu_commands.c
  src/interface/menu_list_box.c
  src/interface/menu_value_bar.c
  src/interface/menu_variables.c
  src/interface/menu_palette.c
  src/interface/menu_transition.c
  src/interface/score.c
  src/interface/config.c
  src/interface/credits_page.c
  src/interface/globe.c
  src/data/ui_image.c
  src/data/ui_script.c
)
target_link_libraries(dune2000_core PUBLIC $<$<PLATFORM_ID:Linux>:m>)
target_include_directories(dune2000_core PUBLIC src)
target_compile_options(dune2000_core PRIVATE
  $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic
    $<$<BOOL:${DUNE2000_WARNINGS_AS_ERRORS}>:-Werror>>
  $<$<C_COMPILER_ID:MSVC>:/W4 $<$<BOOL:${DUNE2000_WARNINGS_AS_ERRORS}>:/WX>>
)

add_executable(dune2000
  src/main.c
  src/platform/sdl_platform.c
)
target_link_libraries(dune2000 PRIVATE dune2000_core SDL3::SDL3)
target_compile_options(dune2000 PRIVATE
  $<$<C_COMPILER_ID:GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic
    $<$<BOOL:${DUNE2000_WARNINGS_AS_ERRORS}>:-Werror>>
  $<$<C_COMPILER_ID:MSVC>:/W4 $<$<BOOL:${DUNE2000_WARNINGS_AS_ERRORS}>:/WX>>
)

enable_testing()
add_subdirectory(tests)

# ---- macOS application bundle ----
# "Dune 2000.app" wraps the same executable with an icon, the SDL3 library
# in Contents/Frameworks and, when DUNE2000_DATA_DIR / DUNE2000_MISSIONS_DIR
# point at an installed copy, the game data in Contents/Resources so the
# bundle runs on its own (see "Running" in README.md for the lookup order).
if(APPLE)
  option(DUNE2000_APP_BUNDLE "Build the Dune 2000.app bundle" ON)
  set(DUNE2000_DATA_DIR "" CACHE PATH "Data directory copied into the bundle (optional)")
  set(DUNE2000_MISSIONS_DIR "" CACHE PATH "MISSIONS directory copied into the bundle (optional)")
  set(DUNE2000_MUSIC_DIR "" CACHE PATH "The CD's MUSIC directory copied into the bundle (optional)")
  set(DUNE2000_MOVIES_DIR "" CACHE PATH "The CD's MOVIES directory copied into the bundle (optional)")
endif()
if(APPLE AND DUNE2000_APP_BUNDLE)
  set(DUNE2000_ICON "${CMAKE_SOURCE_DIR}/packaging/macos/Dune2000.icns")
  add_executable(dune2000_app MACOSX_BUNDLE
    src/main.c
    src/platform/sdl_platform.c
    "${DUNE2000_ICON}"
  )
  target_link_libraries(dune2000_app PRIVATE dune2000_core SDL3::SDL3)
  target_compile_options(dune2000_app PRIVATE -Wall -Wextra -Wpedantic $<$<BOOL:${DUNE2000_WARNINGS_AS_ERRORS}>:-Werror>)
  set_source_files_properties("${DUNE2000_ICON}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(dune2000_app PROPERTIES
    OUTPUT_NAME "Dune 2000"
    MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_NAME "Dune 2000"
    MACOSX_BUNDLE_GUI_IDENTIFIER "dev.yankikucuk.dune2000"
    MACOSX_BUNDLE_ICON_FILE "Dune2000.icns"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "0.1"
    MACOSX_BUNDLE_BUNDLE_VERSION "1"
    MACOSX_BUNDLE_COPYRIGHT "Dune 2000 is a trademark of its owners; this is an independent rewrite."
    BUILD_RPATH "@executable_path/../Frameworks"
  )
  set(DUNE2000_BUNDLE_DIR "$<TARGET_BUNDLE_DIR:dune2000_app>")
  # the SDL3 dynamic library travels inside the bundle
  add_custom_command(TARGET dune2000_app POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${DUNE2000_BUNDLE_DIR}/Contents/Frameworks"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:SDL3::SDL3>" "${DUNE2000_BUNDLE_DIR}/Contents/Frameworks/"
    COMMAND "${CMAKE_SOURCE_DIR}/packaging/macos/bundle_sdl.sh" "$<TARGET_FILE:dune2000_app>"
    VERBATIM
  )
  if(DUNE2000_DATA_DIR)
    add_custom_command(TARGET dune2000_app POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${DUNE2000_DATA_DIR}" "${DUNE2000_BUNDLE_DIR}/Contents/Resources/Data"
      VERBATIM)
  endif()
  if(DUNE2000_MOVIES_DIR)
    add_custom_command(TARGET dune2000_app POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${DUNE2000_MOVIES_DIR}" "${DUNE2000_BUNDLE_DIR}/Contents/Resources/MOVIES"
      VERBATIM)
  endif()
  if(DUNE2000_MUSIC_DIR)
    add_custom_command(TARGET dune2000_app POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${DUNE2000_MUSIC_DIR}" "${DUNE2000_BUNDLE_DIR}/Contents/Resources/MUSIC"
      VERBATIM)
  endif()
  if(DUNE2000_MISSIONS_DIR)
    add_custom_command(TARGET dune2000_app POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory "${DUNE2000_MISSIONS_DIR}" "${DUNE2000_BUNDLE_DIR}/Contents/Resources/MISSIONS"
      VERBATIM)
  endif()
endif()
