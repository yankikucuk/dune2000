# Locate SDL3. A preinstalled package (Homebrew, vcpkg, distribution
# package) is preferred; otherwise the library is fetched and built from
# the official release tag so that CI machines need nothing preinstalled.
find_package(SDL3 CONFIG QUIET)
if(NOT SDL3_FOUND)
  message(STATUS "SDL3 not found on the system, fetching release 3.2.22")
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG release-3.2.22
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(SDL3)
endif()
