#include "pads.h"

volatile uint8_t pads_now[2];
volatile uint8_t pads_usb[2];

#define STICK 200       // of 512: past this the stick counts as a direction

uint8_t pad_to_nes(const pad_in *p)
{
    uint8_t b = 0;
    if (p->east || p->north) b |= NES_A;
    if (p->south || p->west) b |= NES_B;
    if (p->select) b |= NES_SELECT;
    if (p->start) b |= NES_START;
    bool up = p->up || p->stick_y < -STICK, down = p->down || p->stick_y > STICK;
    bool left = p->left || p->stick_x < -STICK, right = p->right || p->stick_x > STICK;
    if (up && !down) b |= NES_UP;
    if (down && !up) b |= NES_DOWN;
    if (left && !right) b |= NES_LEFT;
    if (right && !left) b |= NES_RIGHT;
    return b;
}
