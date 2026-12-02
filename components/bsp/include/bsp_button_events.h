// Button identifiers and events shared by the board driver and host applications.
#pragma once

typedef enum {
    BSP_BTN_UP = 0,
    BSP_BTN_DOWN,
    BSP_BTN_OK,
} bsp_btn_t;

typedef enum {
    BSP_BTN_PRESS = 0,
    BSP_BTN_CLICK,
    BSP_BTN_DOUBLE,
    BSP_BTN_LONG,
    BSP_BTN_RELEASE, // Physical release; click classification may still be pending.
    BSP_BTN_END,     // This button's gesture is complete, including unassigned multi-clicks.
} bsp_btn_ev_t;
