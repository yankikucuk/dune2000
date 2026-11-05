#!/bin/sh
# Point the bundled executable at the SDL3 library inside Contents/Frameworks.
# Usage: bundle_sdl.sh <executable>
# The load command written by the linker names the library by the path it was
# linked from (a Homebrew symlink, usually); it is rewritten to @rpath so the
# copy in the bundle is used.
set -e
executable="$1"
for library in $(otool -L "$executable" | awk '/libSDL3/ {print $1}'); do
    install_name_tool -change "$library" "@rpath/$(basename "$library")" "$executable"
done
