cmake_minimum_required(VERSION 3.20)
project(audio_streamer C ASM)

set(CUBE_F4 "$ENV{USERPROFILE}/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3" CACHE PATH "STM32CubeF4 package")
file(TO_CMAKE_PATH "${CUBE_F4}" CUBE_F4)
set(HAL ${CUBE_F4}/Drivers/STM32F4xx_HAL_Driver)
set(DEV ${CUBE_F4}/Drivers/CMSIS/Device/ST/STM32F4xx)
set(USBD ${CUBE_F4}/Middlewares/ST/STM32_USB_Device_Library)

add_library(cube OBJECT
  ${HAL}/Src/stm32f4xx_hal.c
  ${HAL}/Src/stm32f4xx_hal_cortex.c
  ${HAL}/Src/stm32f4xx_hal_dma.c
  ${HAL}/Src/stm32f4xx_hal_flash.c
  ${HAL}/Src/stm32f4xx_hal_flash_ex.c
  ${HAL}/Src/stm32f4xx_hal_gpio.c
  ${HAL}/Src/stm32f4xx_hal_i2s.c
  ${HAL}/Src/stm32f4xx_hal_i2s_ex.c
  ${HAL}/Src/stm32f4xx_hal_pcd.c
  ${HAL}/Src/stm32f4xx_hal_pcd_ex.c
  ${HAL}/Src/stm32f4xx_hal_pwr_ex.c
  ${HAL}/Src/stm32f4xx_hal_rcc.c
  ${HAL}/Src/stm32f4xx_hal_rcc_ex.c
  ${HAL}/Src/stm32f4xx_ll_usb.c
  ${USBD}/Core/Src/usbd_core.c
  ${USBD}/Core/Src/usbd_ctlreq.c
  ${USBD}/Core/Src/usbd_ioreq.c
  ${DEV}/Source/Templates/system_stm32f4xx.c
  ${DEV}/Source/Templates/gcc/startup_stm32f411xe.s)

add_executable(audio_streamer src/main.c src/audio_io.c src/mic_dsp.c src/settings.c
  src/test_tone.c src/usb_control.c src/usb_audio.c src/usbd_conf.c src/usbd_desc.c $<TARGET_OBJECTS:cube>)
target_compile_options(audio_streamer PRIVATE -Wall -Wextra)

set_source_files_properties(src/mic_dsp.c src/audio_io.c PROPERTIES COMPILE_OPTIONS "-O3;-ffp-contract=off;-fno-tree-loop-distribute-patterns")

foreach(t cube audio_streamer)
  target_include_directories(${t} PRIVATE src)
  target_include_directories(${t} SYSTEM PRIVATE ${HAL}/Inc ${DEV}/Include
    ${CUBE_F4}/Drivers/CMSIS/Include ${USBD}/Core/Inc)
  target_compile_definitions(${t} PRIVATE STM32F411xE USE_HAL_DRIVER HSE_VALUE=25000000U)
  target_compile_options(${t} PRIVATE -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
    -O2 -g3 -ffunction-sections -fdata-sections)
endforeach()

set(LD ${CMAKE_SOURCE_DIR}/STM32F411CE_FLASH.ld)
target_link_options(audio_streamer PRIVATE -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
  --specs=nano.specs --specs=nosys.specs -T${LD} -Wl,--gc-sections -Wl,-Map=audio_streamer.map)
set_target_properties(audio_streamer PROPERTIES SUFFIX .elf LINK_DEPENDS ${LD})
target_link_libraries(audio_streamer PRIVATE m)
add_custom_command(TARGET audio_streamer POST_BUILD COMMAND ${CMAKE_SIZE} $<TARGET_FILE:audio_streamer>)
