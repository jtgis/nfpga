// TinyUSB settings for the USB-pad builds: the Pico's own USB port is a USB host.
// (The serial-menu builds use the Pico SDK's USB serial instead and don't see this file.)
#pragma once

#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU            OPT_MCU_RP2040
#endif
#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS             OPT_OS_PICO
#endif

#define CFG_TUSB_RHPORT0_MODE   OPT_MODE_HOST
#define CFG_TUH_ENABLED         1
#define CFG_TUH_ENUMERATION_BUFSIZE 512     // a DualSense's configuration is about 230 bytes
#define CFG_TUH_HUB             1           // a small hub takes a second pad
#define CFG_TUH_DEVICE_MAX      4           // the hub and up to three devices behind it
#define CFG_TUH_HID             6           // HID interfaces (pads often have several)
#define CFG_TUH_HID_EPIN_BUFSIZE  64
#define CFG_TUH_HID_EPOUT_BUFSIZE 64
