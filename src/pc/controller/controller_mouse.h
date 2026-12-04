#ifndef CONTROLLER_MOUSE_H
#define CONTROLLER_MOUSE_H

#include "controller_api.h"

extern int mouse_x;
extern int mouse_y;
extern u32 gMouseButtons;

#define MOUSE_BUTTON_LEFT_MASK  (1 << 0)
#define MOUSE_BUTTON_MIDDLE_MASK (1 << 1)
#define MOUSE_BUTTON_RIGHT_MASK (1 << 2)

#define VK_BASE_MOUSE 0x2000

extern struct ControllerAPI controller_mouse;

#endif
