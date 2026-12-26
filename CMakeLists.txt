# Medal of Honor: Frontline (original Xbox), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(mohfl LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, else downloaded. The files in src that take the place of the SDK's own are of this version of it,
# another one does not fit them
set(XBE_SDK_COMMIT 9fe39bb293423aafa47bce44c9ad68d9aadbde76)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG ${XBE_SDK_COMMIT})
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()
# XDK 4928, which this version of the SDK does not have, where its tools look for it
foreach(file layout.toml signatures.toml)
    configure_file(config/xdk/4928/${file} ${SDK}/xdk/4928/${file} COPYONLY)
endforeach()
include(${SDK}/cmake/XbeRecomp.cmake)

file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER XBE_HOST_SOURCES EXCLUDE REGEX "/src/game/")
# the game builds its own copies of these, in src/app, src/gpu and src/d3d; the headers there are found before the SDK's
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/(app/game_files|app/main|app/settings|gpu/backend_common|gpu/d3d11|gpu/d3d12|gpu/vulkan|gpu/texture|gpu/texturedumper|xdk/d3d8)\\.cpp$")
# the sound (src/audio and src/xdk) is a newer SDK's, 909742f, as it is there: it gets the names this one lacks first
list(FILTER XBE_RUNTIME_SOURCES EXCLUDE REGEX "/(audio/xaudio2|xdk/dsound|xdk/dsp_image)\\.cpp$")
set_source_files_properties(src/audio/xaudio2.cpp src/xdk/dsound.cpp src/xdk/dsp_image.cpp src/xdk/sound_capture.cpp
                            PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/src/xdk/newer_names.h")

# partitions as xbe_symbols wrote them into config/game.toml
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml)
    file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
    string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
endif()
# no config yet: build.bat writes it with xbe_symbols, the change reconfigures
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 8)
endif()

# target name = GAME_EXE in build.bat, xbe = GAME_XBE
add_xbe_image(MOHFL default.xbe game.toml ${GAME_PARTITIONS} game)

# The executable takes a DLL older than itself for out of date and builds it again (game_code.cpp, Current). A change to
# the host code or to a hook links the executable alone, its exports being the same: the DLL is still the right one.
add_custom_target(MOHFL_current ALL
    COMMAND ${CMAKE_COMMAND} -E touch $<TARGET_FILE:MOHFL_code>
    COMMENT "MOHFL.dll is current"
    VERBATIM)
add_dependencies(MOHFL_current MOHFL MOHFL_code)
