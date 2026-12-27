// nfpga cart reader, Pico W build: Bluetooth pads through Bluepad32 (Apache 2.0) and BTstack.
// Pads pair by themselves when put in pairing mode near the console, and reconnect afterwards.
// The first pad is player 1, the second player 2. Bluetooth runs in the background (interrupts);
// this file only turns each report into NES buttons in pads_now[], which the main loop sends on.
#include <string.h>
#include <pico/cyw43_arch.h>
#include <uni.h>
#include "sdkconfig.h"
#include "pads.h"

#ifndef CONFIG_BLUEPAD32_PLATFORM_CUSTOM
#error "Pico W must use BLUEPAD32_PLATFORM_CUSTOM"
#endif

static volatile int connected;

static int player_of(uni_hid_device_t *d) { return uni_hid_device_get_idx_for_instance(d) & 1; }

static void plat_init(int argc, const char **argv) { ARG_UNUSED(argc); ARG_UNUSED(argv); }

static void plat_on_init_complete(void)
{
    uni_bt_start_scanning_and_autoconnect_unsafe();     // paired pads reconnect; new ones in pairing mode are taken
}

static uni_error_t plat_on_device_discovered(bd_addr_t addr, const char *name, uint16_t cod, uint8_t rssi)
{
    (void)addr; (void)name; (void)rssi;
    uint16_t minor = cod & UNI_BT_COD_MINOR_MASK;
    if ((minor & UNI_BT_COD_MINOR_KEYBOARD) == UNI_BT_COD_MINOR_KEYBOARD || (minor & UNI_BT_COD_MINOR_MICE) == UNI_BT_COD_MINOR_MICE)
        return UNI_ERROR_IGNORE_DEVICE;                 // pads only
    return UNI_ERROR_SUCCESS;
}

static void plat_on_device_connected(uni_hid_device_t *d) { ARG_UNUSED(d); }

static void plat_on_device_disconnected(uni_hid_device_t *d)
{
    pads_now[player_of(d)] = 0;
    if (connected > 0) connected--;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, connected > 0);
}

static uni_error_t plat_on_device_ready(uni_hid_device_t *d)
{
    connected++;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);      // the Pico W's own LED: a pad is connected
    if (d->report_parser.set_player_leds) d->report_parser.set_player_leds(d, (uint8_t)(1 << player_of(d)));
    return UNI_ERROR_SUCCESS;
}

static void plat_on_controller_data(uni_hid_device_t *d, uni_controller_t *ctl)
{
    if (ctl->klass != UNI_CONTROLLER_CLASS_GAMEPAD) return;
    const uni_gamepad_t *g = &ctl->gamepad;
    pad_in p = {
        .south = g->buttons & BUTTON_A, .east = g->buttons & BUTTON_B, .west = g->buttons & BUTTON_X, .north = g->buttons & BUTTON_Y,
        .select = g->misc_buttons & MISC_BUTTON_SELECT, .start = g->misc_buttons & MISC_BUTTON_START,
        .up = g->dpad & DPAD_UP, .down = g->dpad & DPAD_DOWN, .left = g->dpad & DPAD_LEFT, .right = g->dpad & DPAD_RIGHT,
        .stick_x = g->axis_x, .stick_y = g->axis_y,
    };
    pads_now[player_of(d)] = pad_to_nes(&p);
}

static const uni_property_t *plat_get_property(uni_property_idx_t idx) { ARG_UNUSED(idx); return NULL; }
static void plat_on_oob_event(uni_platform_oob_event_t event, void *data) { ARG_UNUSED(event); ARG_UNUSED(data); }

static struct uni_platform plat = {
    .name = "nfpga",
    .init = plat_init,
    .on_init_complete = plat_on_init_complete,
    .on_device_discovered = plat_on_device_discovered,
    .on_device_connected = plat_on_device_connected,
    .on_device_disconnected = plat_on_device_disconnected,
    .on_device_ready = plat_on_device_ready,
    .on_oob_event = plat_on_oob_event,
    .on_controller_data = plat_on_controller_data,
    .get_property = plat_get_property,
};

bool bt_init(void)
{
    if (cyw43_arch_init()) return false;
    uni_platform_set_custom(&plat);
    uni_init(0, NULL);
    return true;
}

void bt_forget_pads(void) { uni_bt_del_keys_safe(); }
int  bt_pads_connected(void) { return connected; }
