# CMake toolchain for Nintendo 3DS builds using devkitPro/devkitARM.
# This file is loaded before project() so CMake identifies the actual cross
# compiler and never applies the macOS host compiler's architecture/link flags.

if(NOT DEFINED ENV{DEVKITPRO} OR "$ENV{DEVKITPRO}" STREQUAL "")
    message(FATAL_ERROR "DEVKITPRO is not set. Install devkitPro and export DEVKITPRO.")
endif()
if(NOT DEFINED ENV{DEVKITARM} OR "$ENV{DEVKITARM}" STREQUAL "")
    message(FATAL_ERROR "DEVKITARM is not set. Install devkitARM and export DEVKITARM.")
endif()

set(DEVKITPRO_ROOT "$ENV{DEVKITPRO}")
set(DEVKITARM_ROOT "$ENV{DEVKITARM}")

# Match cpp3ds' MSYS-to-CMake path conversion for Windows hosts.
if(CMAKE_HOST_WIN32)
    string(REGEX REPLACE "^/([a-zA-Z])/" "\\1:/" DEVKITPRO_ROOT "${DEVKITPRO_ROOT}")
    string(REGEX REPLACE "^/([a-zA-Z])/" "\\1:/" DEVKITARM_ROOT "${DEVKITARM_ROOT}")
endif()
file(TO_CMAKE_PATH "${DEVKITPRO_ROOT}" DEVKITPRO_ROOT)
file(TO_CMAKE_PATH "${DEVKITARM_ROOT}" DEVKITARM_ROOT)

if(NOT EXISTS "${DEVKITARM_ROOT}/bin/arm-none-eabi-gcc" OR
   NOT EXISTS "${DEVKITARM_ROOT}/bin/arm-none-eabi-g++")
    message(FATAL_ERROR "devkitARM compiler not found under ${DEVKITARM_ROOT}/bin")
endif()

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR armv6k)

set(CMAKE_C_COMPILER "${DEVKITARM_ROOT}/bin/arm-none-eabi-gcc" CACHE FILEPATH "devkitARM C compiler" FORCE)
set(CMAKE_CXX_COMPILER "${DEVKITARM_ROOT}/bin/arm-none-eabi-g++" CACHE FILEPATH "devkitARM C++ compiler" FORCE)
set(CMAKE_AR "${DEVKITARM_ROOT}/bin/arm-none-eabi-ar" CACHE FILEPATH "devkitARM archiver" FORCE)
set(CMAKE_RANLIB "${DEVKITARM_ROOT}/bin/arm-none-eabi-ranlib" CACHE FILEPATH "devkitARM ranlib" FORCE)
set(CMAKE_STRIP "${DEVKITARM_ROOT}/bin/arm-none-eabi-strip" CACHE FILEPATH "devkitARM strip" FORCE)
set(CMAKE_SIZE "${DEVKITARM_ROOT}/bin/arm-none-eabi-size" CACHE FILEPATH "devkitARM size" FORCE)
set(CMAKE_OBJCOPY "${DEVKITARM_ROOT}/bin/arm-none-eabi-objcopy" CACHE FILEPATH "devkitARM objcopy" FORCE)

# Compiler identification/ABI checks must not try to link a host executable
# with the bare-metal ARM compiler before the project's 3DS link specs apply.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(CMAKE_FIND_ROOT_PATH
    "${DEVKITARM_ROOT}"
    "${DEVKITPRO_ROOT}"
    "${DEVKITPRO_ROOT}/portlibs/3ds"
    "${DEVKITPRO_ROOT}/portlibs/armv6k"
)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
