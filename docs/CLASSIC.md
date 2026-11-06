# Dune 2000 - Classic: approved options

Classic is the exact copy plus modernisation (see
[ADR 0005](adr/0005-three-editions-one-core.md)). Every change is a named
option the owner approved; the exact copy is built without any of them.
Options are numbered C1, C2, ... in the order they were approved, and
each entry says what the original does, what Classic does instead and
which parts of the code it touches. Work on Classic starts after the
exact copy is finished.

## C1 - Full screen at the display's resolution (approved 2026-11-06)

- **Original:** a 640 x 400 screen (DirectDraw, full screen on 1998
  displays); the map view is 480 x 380 pixels below a 20-pixel top bar
  and next to the sidebar (`src/render/framebuffer.h`). The
  exact copy keeps this in a window at a whole-number scale.
- **Classic:** full screen with no black borders, the way OpenRA's
  Dune 2000 mod does it: the game is drawn at the display's resolution
  divided by a whole-number pixel scale, so the art stays sharp and the
  map view grows - the player sees more of the map, from a little
  further out. The sidebar, radar and messages are laid out for the
  larger screen; the menus (640 x 400 pages) are centred.
- **Touches:** the view size, which the exact copy keeps as the
  constants `VIEW_WIDTH` / `VIEW_HEIGHT` / `SCREEN_WIDTH` /
  `SCREEN_HEIGHT`, becomes a runtime value for Classic (frame buffer,
  map view, edge scrolling, centring, radar view box, sidebar layout,
  tooltips); the platform layer opens a full-screen window. The
  simulation in `src/core` does not depend on the view and is not
  changed. Open details for when the work starts: the default pixel
  scale (and whether the player can change it) and the sidebar layout.
