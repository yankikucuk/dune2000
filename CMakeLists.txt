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
  src/core/specials.c
  src/core/explosion.c
  src/core/bullet.c
  src/core/world.c
  src/core/movement.c
  src/core/unit.c
  src/core/building.c
  src/core/production.c
  src/core/delivery.c
  src/core/transport.c
  src/core/combat.c
  src/core/orders.c
  src/core/opponent.c
  src/core/campaign.c
  src/core/save_game.c
  src/core/skirmish.c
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
  src/core/sound.c
  src/audio/audio.c
  src/render/framebuffer.c
  src/render/map_view.c
  src/render/shade.c
  src/interface/interface.c
  src/interface/hud.c
  src/interface/menu.c
  src/interface/menu_commands.c
  src/interface/score.c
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
