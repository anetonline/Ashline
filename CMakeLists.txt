cmake_minimum_required(VERSION 3.20)
project(ashline C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# OpenDoors is vendored as a plain copy of github.com/RealDeuce/OpenDoors.
set(OPENDOORS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/OpenDoors)

# Ashline is a console door on every platform.  On Windows it must link
# OpenDoors::StaticConsole: with plain OpenDoors::Static it links fine but
# OpenDoors refuses to start under a console host.
if(WIN32)
    set(OPENDOORS_LINK_TARGET OpenDoors::StaticConsole)
else()
    set(OPENDOORS_LINK_TARGET OpenDoors::Static)
endif()

add_executable(ashline src/main.c src/term.c src/caps.c src/inflate.c src/hd_data.c src/lo_data.c src/snd.c src/sound_data.c src/music_data.c
    src/game.c src/view_text.c src/view_lo.c src/view_hd.c src/scores.c src/files.c src/prefs.c src/ibbs.c)
target_compile_options(ashline PRIVATE -Wall -Wextra)
if(ASH_TESTING)
    target_compile_definitions(ashline PRIVATE ASH_TESTING)
endif()
if(WIN32)
    # The resource object only defines resources, so a static library would
    # drop it; add it directly so the local window's toolbar icons appear.
    target_sources(ashline PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/OpenDoors/src/ODRes.rc)
    target_link_libraries(ashline PRIVATE winhttp)
else()
    target_link_libraries(ashline PRIVATE m)
endif()
target_link_libraries(ashline PRIVATE ${OPENDOORS_LINK_TARGET})
