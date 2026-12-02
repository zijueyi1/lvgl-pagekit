# Cross-compilation settings for the Cortex-M4 board variant.
#
# Requires arm-none-eabi-gcc. The host presets do not depend on it, so a machine
# without the toolchain can still build and run the SDL demo; only the
# `arm-none-eabi` preset needs it on PATH.
#
# Verified with GNU Arm Embedded 14.2.rel1 on arm64 macOS:
#   export PATH="$HOME/opt/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi/bin:$PATH"
#   cmake --preset arm-none-eabi && cmake --build --preset arm-none-eabi
#   -> libpagekit.a 8.6 KiB, liblvgl.a 248.4 KiB (text+data), elf32-littlearm/armv7e-m
#
# Produces static archives only: there is no linker script, startup file or board
# main yet, so there is no .elf to flash.

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(PAGEKIT_TARGET_MCU "at32f435" CACHE STRING "Board variant to compile for")

set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_CXX_COMPILER arm-none-eabi-g++)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_AR arm-none-eabi-ar)
set(CMAKE_OBJCOPY arm-none-eabi-objcopy)
set(CMAKE_SIZE arm-none-eabi-size)

set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(PAGEKIT_MCU_FLAGS "-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard")
set(CMAKE_C_FLAGS_INIT "${PAGEKIT_MCU_FLAGS} -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS_INIT "${PAGEKIT_MCU_FLAGS} -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${PAGEKIT_MCU_FLAGS} -Wl,--gc-sections -specs=nano.specs -specs=nosys.specs")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
