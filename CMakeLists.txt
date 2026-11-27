cmake_minimum_required(VERSION 3.10)

# Keep host builds and the Nintendo 3DS cross-build in separate CMake trees.
# The ARM toolchain must be selected before project() enables C/C++.
option(BUILD_3DS_APP "Build the Nintendo 3DS application" ON)
option(BUILD_STANDALONE_SERVER "Build the separate desktop server" OFF)
option(BUILD_DESKTOP_EMULATOR "Build the desktop emulator" OFF)

if(BUILD_3DS_APP)
    if(BUILD_STANDALONE_SERVER OR BUILD_DESKTOP_EMULATOR)
        message(FATAL_ERROR
            "The 3DS cross-build and desktop targets must use separate build directories. "
            "For a desktop build, configure with -DBUILD_3DS_APP=OFF and enable the "
            "desired desktop option(s).")
    endif()

    if(NOT CMAKE_TOOLCHAIN_FILE)
        set(CMAKE_TOOLCHAIN_FILE
            "${CMAKE_CURRENT_LIST_DIR}/cmake/devkitarm-toolchain.cmake"
            CACHE FILEPATH "Nintendo 3DS DevkitARM toolchain" FORCE)
    endif()
endif()

# Project name without spaces or special characters
project("DrawAttack")

set(APP_TITLE "DrawAttack")
set(APP_DESCRIPTION "Multiplayer drawing battle game.")
set(APP_AUTHOR "Programs By Josh")
set(APP_ICON ${PROJECT_SOURCE_DIR}/res/app/icon.png)

# CIA values
set(APP_UNIQUE_ID 0x7718)
set(APP_PRODUCT_CODE ${PROJECT_NAME})
set(BANNER_IMAGE ${PROJECT_SOURCE_DIR}/res/app/banner.png)
set(BANNER_SOUND ${PROJECT_SOURCE_DIR}/res/app/banner.wav)
set(CIA_CONFIG ${PROJECT_SOURCE_DIR}/res/app/cia.rsf)

# Include cpp3ds CMake module.
set(CPP3DS $ENV{CPP3DS})
if(NOT CPP3DS)
    message(FATAL_ERROR "You need to set the env variable CPP3DS before compiling.")
endif()
set(CMAKE_MODULE_PATH "${CPP3DS}/cmake" ${CMAKE_MODULE_PATH})

# cpp3ds detects the build host using CMAKE_SYSTEM_NAME. In a real cross-build,
# that variable correctly names the target (Generic), so temporarily expose the
# host name only while loading cpp3ds' host-side tool discovery logic.
if(BUILD_3DS_APP)
    set(_DRAWATTACK_TARGET_SYSTEM_NAME "${CMAKE_SYSTEM_NAME}")
    set(CMAKE_SYSTEM_NAME "${CMAKE_HOST_SYSTEM_NAME}")
    include(cpp3ds)
    set(CMAKE_SYSTEM_NAME "${_DRAWATTACK_TARGET_SYSTEM_NAME}")
    unset(_DRAWATTACK_TARGET_SYSTEM_NAME)
else()
    include(cpp3ds)
endif()

include_directories(
    ${PROJECT_SOURCE_DIR}/external/tween-engine/include
)

FILE(GLOB_RECURSE TWEEN_ENGINE_SOURCE ${PROJECT_SOURCE_DIR}/external/tween-engine/src/*.cpp)
set(SOURCE_FILES
    ${PROJECT_SOURCE_DIR}/src/main.cpp
    ${PROJECT_SOURCE_DIR}/src/DrawAttack.cpp
    ${PROJECT_SOURCE_DIR}/src/GameAudio.cpp
    ${PROJECT_SOURCE_DIR}/src/DrawingBoard.cpp
    ${PROJECT_SOURCE_DIR}/src/TweenTransformable.cpp
    ${PROJECT_SOURCE_DIR}/src/SpeechBubble.cpp
    ${PROJECT_SOURCE_DIR}/src/Notification.cpp
    ${PROJECT_SOURCE_DIR}/src/ServerListItem.cpp
    ${PROJECT_SOURCE_DIR}/src/ServerList.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/PBJHttp.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/PBJWebSocket.cpp
    ${PROJECT_SOURCE_DIR}/src/ScoreBoard.cpp
    ${PROJECT_SOURCE_DIR}/src/ChatLog.cpp
    ${PROJECT_SOURCE_DIR}/src/RichText.cpp
    ${PROJECT_SOURCE_DIR}/src/GUI/Button.cpp
    ${PROJECT_SOURCE_DIR}/src/GUI/NinePatch.cpp
    ${PROJECT_SOURCE_DIR}/src/Keyboard/Keyboard.cpp
    ${PROJECT_SOURCE_DIR}/src/Keyboard/tinyxml2.cpp
    ${PROJECT_SOURCE_DIR}/src/States/StateStack.cpp
    ${PROJECT_SOURCE_DIR}/src/States/State.cpp
    ${PROJECT_SOURCE_DIR}/src/States/TitleState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/ServerSelectState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/ServerSourceState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/ManualServerState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/PlayState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/PauseState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/TransitionMessageState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/NameSelectState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/LoadingState.cpp
    ${PROJECT_SOURCE_DIR}/src/States/ColorPickerState.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/Client.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/Player.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/NetworkEvents.cpp
    ${TWEEN_ENGINE_SOURCE}
)
set(SERVER_SOURCE_FILES
    ${PROJECT_SOURCE_DIR}/src/server.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/Server.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/ServerConfig.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/Player.cpp
    ${PROJECT_SOURCE_DIR}/src/Network/NetworkEvents.cpp
    ${PROJECT_SOURCE_DIR}/src/Keyboard/tinyxml2.cpp
)

set(SHADER_AS nihstro)
FILE(GLOB_RECURSE SHADER_FILES ${PROJECT_SOURCE_DIR}/res/shaders/[^.]*)

if(BUILD_STANDALONE_SERVER)
    # Desktop server target. Configure with BUILD_3DS_APP=OFF.
    include_directories(${CPP3DS}/include)
    link_directories(${CPP3DS}/lib)
    add_executable(${PROJECT_NAME}-server ${SERVER_SOURCE_FILES})
    set_target_properties(${PROJECT_NAME}-server PROPERTIES COMPILE_DEFINITIONS "EMULATION")
    set_target_properties(${PROJECT_NAME}-server PROPERTIES COMPILE_FLAGS "-std=c++11")
    target_link_libraries(${PROJECT_NAME}-server cpp3ds-emu sfml-system mbedtls mbedx509 mbedcrypto)
endif()

##################################################
# Don't usually need to change anything below
##################################################
set(CPP3DS_ARM_FLAGS "-O2 -fno-rtti -fno-exceptions -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft")
set(CPP3DS_EMU_FLAGS "-O0")

set(CPP3DS_ARM_LIBS cpp3ds-window cpp3ds-graphics cpp3ds-audio cpp3ds-network cpp3ds-system citro3d mbedtls mbedx509 mbedcrypto ctru freetype png z vorbisidec ogg bz2 speex speexdsp fmt)
set(CPP3DS_EMU_LIBS cpp3ds-emu sfml-graphics sfml-window sfml-system sfml-network sfml-audio openal GLEW GL jpeg freetype vorbisenc vorbisfile vorbis ogg mbedtls mbedx509 mbedcrypto pthread speex speexdsp)

if(BUILD_3DS_APP)
    add_subdirectory(${CPP3DS}/cmake/template_arm build/arm)

    # libctru deprecated the legacy ARM11/_3DS preprocessor defines.
    # Its current headers expect __3DS__. The cpp3ds ARM template still adds
    # _3DS, so normalize the generated application target after it is created.
    if(TARGET "${APP_TITLE}.elf")
        get_target_property(DRAWATTACK_ARM_DEFINITIONS "${APP_TITLE}.elf" COMPILE_DEFINITIONS)
        if(NOT DRAWATTACK_ARM_DEFINITIONS)
            set(DRAWATTACK_ARM_DEFINITIONS "")
        endif()
        list(REMOVE_ITEM DRAWATTACK_ARM_DEFINITIONS "ARM11" "_3DS")
        list(APPEND DRAWATTACK_ARM_DEFINITIONS "__3DS__")
        list(REMOVE_DUPLICATES DRAWATTACK_ARM_DEFINITIONS)
        set_target_properties("${APP_TITLE}.elf" PROPERTIES
            COMPILE_DEFINITIONS "${DRAWATTACK_ARM_DEFINITIONS}"
        )
    else()
        message(FATAL_ERROR "cpp3ds ARM template did not create expected target '${APP_TITLE}.elf'")
    endif()
endif()

if(BUILD_DESKTOP_EMULATOR)
    # Desktop emulator target. Configure with BUILD_3DS_APP=OFF.
    add_subdirectory(${CPP3DS}/cmake/template_emu build/emu)
endif()
