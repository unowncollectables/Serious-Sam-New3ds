# Minimal devkitARM toolchain file for configuring the fgs Serious Engine
# tree for New 3DS (Phase 0 probe). devkitPro's 3ds-cmake package is not
# installed on this VM, so this file supplies the basics by hand.
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
# SAM3DS: select the PLATFORM_3DS branch in the fgs CMake plumbing.
set(N3DS TRUE CACHE BOOL "Build for Nintendo 3DS" FORCE)
set(DEVKITPRO "/opt/devkitpro" CACHE PATH "")
set(DEVKITARM "${DEVKITPRO}/devkitARM" CACHE PATH "")
set(CMAKE_C_COMPILER   "${DEVKITARM}/bin/arm-none-eabi-gcc")
set(CMAKE_CXX_COMPILER "${DEVKITARM}/bin/arm-none-eabi-g++")
set(CMAKE_AR           "${DEVKITARM}/bin/arm-none-eabi-ar" CACHE FILEPATH "")
set(CMAKE_RANLIB       "${DEVKITARM}/bin/arm-none-eabi-ranlib" CACHE FILEPATH "")
set(ARCH_FLAGS "-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations")
set(CMAKE_C_FLAGS   "${ARCH_FLAGS} -D__3DS__ -DARM11 -D_3DS" CACHE STRING "")
set(CMAKE_CXX_FLAGS "${ARCH_FLAGS} -D__3DS__ -DARM11 -D_3DS" CACHE STRING "")
set(CMAKE_FIND_ROOT_PATH "${DEVKITPRO}/portlibs/3ds" "${DEVKITPRO}/libctru")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
