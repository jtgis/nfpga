# nfpga cart reader firmware.
#   Raspberry Pi Pico (NES and USB pads):
#     cmake -B build -DPICO_SDK_PATH=/path/to/pico-sdk && make -C build            -> build/nfpga_reader.uf2 (+ _serial)
#   Raspberry Pi Pico W (adds Bluetooth pads). Both builds need the SDK's lib/tinyusb submodule. The W build needs Bluepad32 4.2.0 and Pico SDK 2.1.1 with its btstack and
#   cyw43-driver submodules checked out (later Bluepad32 versions need a newer BTstack than that SDK has):
#     git -C /path/to/pico-sdk submodule update --init lib/btstack lib/cyw43-driver lib/tinyusb
#     git clone --branch 4.2.0 https://github.com/ricardoquesada/bluepad32
#     cmake -B build_w -DPICO_BOARD=pico_w -DBLUEPAD32_ROOT=/path/to/bluepad32 -DPICO_SDK_PATH=... && make -C build_w   -> build_w/nfpga_reader_w.uf2 (+ _serial)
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
set(USB_SRC src/usb_pads.c src/usb_host_pico.c)

# Two firmware files per board, from the same source:
#   nfpga_reader[_w].uf2         the Pico's USB port reads wired USB pads (normal use)
#   nfpga_reader[_w]_serial.uf2  the Pico's USB port is a serial port instead: save backups (l, r),
#                                and on the Pico W forgetting paired pads (f) and the pad count (p)
# (the Pico SDK can't have its USB serial and a USB host in one build)
if(NFPGA_BT)
    set(APP nfpga_reader_w)
    include_directories(src/bt)                      # btstack_config.h and sdkconfig.h, for Bluepad32 and BTstack too
    set(BTSTACK_ROOT ${PICO_SDK_PATH}/lib/btstack)
    include_directories(${BTSTACK_ROOT}/3rd-party/bluedroid/encoder/include ${BTSTACK_ROOT}/3rd-party/bluedroid/decoder/include ${BTSTACK_ROOT}/src)
    add_subdirectory(${BLUEPAD32_ROOT}/src/components/bluepad32 libbluepad32)
else()
    set(APP nfpga_reader)
endif()

function(nfpga_target name usb)
    add_executable(${name} ${SRC})
    if(NFPGA_BT)
        target_sources(${name} PRIVATE src/bt_pico_w.c)
        target_compile_definitions(${name} PRIVATE NFPGA_BT=1)
        target_include_directories(${name} PRIVATE ${BLUEPAD32_ROOT}/src/components/bluepad32/include)
        # Bluetooth runs from interrupts, so the reader's own loop stays as it is
        # (the SDK's ready-made "threadsafe_background" target needs lwIP checked out; this is the same thing without it)
        target_compile_definitions(${name} PRIVATE PICO_CYW43_ARCH_THREADSAFE_BACKGROUND=1)
        target_link_libraries(${name} pico_cyw43_arch pico_async_context_threadsafe_background pico_btstack_classic pico_btstack_ble pico_btstack_cyw43 bluepad32)
    endif()
    target_compile_options(${name} PRIVATE -O2 -Wall)
    target_link_libraries(${name} pico_stdlib pico_flash hardware_spi hardware_uart hardware_flash hardware_sync)
    if(usb)
        target_sources(${name} PRIVATE ${USB_SRC})
        target_compile_definitions(${name} PRIVATE NFPGA_USB=1)
        target_include_directories(${name} PRIVATE src src/usb)      # src/usb/tusb_config.h: USB host
        target_link_libraries(${name} pico_multicore tinyusb_host)
        pico_enable_stdio_usb(${name} 0)
    else()
        pico_enable_stdio_usb(${name} 1)
    endif()
    pico_enable_stdio_uart(${name} 0)
    pico_add_extra_outputs(${name})
endfunction()

nfpga_target(${APP} 1)
nfpga_target(${APP}_serial 0)
