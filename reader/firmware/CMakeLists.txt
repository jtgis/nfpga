# nfpga cart reader firmware.
#   Raspberry Pi Pico (wired pads only):
#     cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk && make -C build            -> build/nfpga_reader.uf2
#   Raspberry Pi Pico W (adds Bluetooth pads). Needs Bluepad32 4.2.0 and Pico SDK 2.1.1 with its btstack and
#   cyw43-driver submodules checked out (later Bluepad32 versions need a newer BTstack than that SDK has):
#     git -C /path/to/pico-sdk submodule update --init lib/btstack lib/cyw43-driver
#     git clone --branch 4.2.0 https://github.com/ricardoquesada/bluepad32
#     cmake -B build_w -DPICO_BOARD=pico_w -DBLUEPAD32_ROOT=/path/to/bluepad32 -DPICO_SDK_PATH=... && make -C build_w   -> build_w/nfpga_reader_w.uf2
# Copy the .uf2 to the Pico (hold BOOTSEL while plugging it in).
cmake_minimum_required(VERSION 3.13)
if(PICO_BOARD MATCHES "_w$")
    set(NFPGA_BT 1)
    if(NOT DEFINED BLUEPAD32_ROOT)
        message(FATAL_ERROR "The Pico W build needs -DBLUEPAD32_ROOT=/path/to/bluepad32")
    endif()
endif()
include(pico_sdk_import.cmake)
project(nfpga_reader C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

set(SRC src/main.c src/bus_pico.c src/cart.c src/link.c src/cartdb.c src/backup.c src/flash_pico.c src/pads.c)
if(NFPGA_BT)
    set(APP nfpga_reader_w)
    add_executable(${APP} ${SRC} src/bt_pico_w.c)
    target_compile_definitions(${APP} PRIVATE NFPGA_BT=1)
    include_directories(src/bt)                      # btstack_config.h and sdkconfig.h, for Bluepad32 and BTstack too
    target_include_directories(${APP} PRIVATE ${BLUEPAD32_ROOT}/src/components/bluepad32/include)
    set(BTSTACK_ROOT ${PICO_SDK_PATH}/lib/btstack)
    include_directories(${BTSTACK_ROOT}/3rd-party/bluedroid/encoder/include ${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/include ${BTSTACK_ROOT}/src)
    add_subdirectory(${BLUEPAD32_ROOT}/src/components/bluepad32 libbluepad32)
    # Bluetooth runs from interrupts, so the reader's own loop stays as it is
    # (the SDK's ready-made "threadsafe_background" target needs lwIP checked out; this is the same thing without it)
    target_compile_definitions(${APP} PRIVATE PICO_CYW43_ARCH_THREADSAFE_BACKGROUND=1)
    target_link_libraries(${APP} pico_cyw43_arch pico_async_context_threadsafe_background pico_btstack_classic pico_btstack_ble pico_btstack_cyw43 bluepad32)
else()
    set(APP nfpga_reader)
    add_executable(${APP} ${SRC})
endif()
target_compile_options(${APP} PRIVATE -O2 -Wall)
target_link_libraries(${APP} pico_stdlib hardware_spi hardware_uart hardware_flash hardware_sync)
pico_enable_stdio_usb(${APP} 1)
pico_enable_stdio_uart(${APP} 0)
pico_add_extra_outputs(${APP})
