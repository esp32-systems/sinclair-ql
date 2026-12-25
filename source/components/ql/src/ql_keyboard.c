// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_keyboard.c
//      Purpose :   The QL's keyboard, from the USB keyboard.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      PC keys are QL keys by position. Each frame the keys down make the QL's matrix (for
//      KEYROW), and each key that has gone down is sent to the IPC, with SHIFT, CTRL and
//      ALT as they are then. Also :
//
//      PC key          QL key
//      `               £
//      Backspace       CTRL + left (delete the character to the left)
//      Delete          CTRL + right (delete the character under the cursor)
//      Either Enter    ENTER
//
//      A key code is (7 - row) * 8 + column of the QL's matrix.
//
//      The QL's joysticks are keys : one is the cursor keys and SPACE, the other F4 (up),
//      F2 (down), F1 (left), F3 (right) and F5 (fire) (MAME's ql.cpp ; which port is CTL1
//      isn't confirmed). The first gamepad, and the numeric keypad (8 2 4 6, 7 9 1 3, fire
//      0 or 5), press the cursor keys and SPACE ; the second gamepad F1-F5. They are in the
//      matrix (KEYROW) and are sent as keys, as the keyboard's are.
//

#include "ql_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "hid_module.h"

#define WITH_CTRL       (0x100)                                                     // Pressed with CTRL
#define QL_SHIFT        (0x00)                                                      // The modifier keys' codes
#define QL_CTRL         (0x01)
#define QL_ALT          (0x02)

static const uint16_t keyMap[][2] = {
    { KEY_LEFTSHIFT,QL_SHIFT },{ KEY_RIGHTSHIFT,QL_SHIFT },{ KEY_LEFTCTRL,QL_CTRL },{ KEY_RIGHTCTRL,QL_CTRL },
    { KEY_LEFTALT,QL_ALT },{ KEY_RIGHTALT,QL_ALT },
    { KEY_A,0x1C },{ KEY_B,0x2C },{ KEY_C,0x2B },{ KEY_D,0x1E },{ KEY_E,0x0C },{ KEY_F,0x24 },
    { KEY_G,0x26 },{ KEY_H,0x1A },{ KEY_I,0x12 },{ KEY_J,0x1F },{ KEY_K,0x22 },{ KEY_L,0x18 },
    { KEY_M,0x2E },{ KEY_N,0x06 },{ KEY_O,0x17 },{ KEY_P,0x1D },{ KEY_Q,0x0B },{ KEY_R,0x14 },
    { KEY_S,0x23 },{ KEY_T,0x0E },{ KEY_U,0x0F },{ KEY_V,0x04 },{ KEY_W,0x11 },{ KEY_X,0x03 },
    { KEY_Y,0x16 },{ KEY_Z,0x29 },
    { KEY_0,0x0D },{ KEY_1,0x1B },{ KEY_2,0x09 },{ KEY_3,0x19 },{ KEY_4,0x3E },{ KEY_5,0x3A },
    { KEY_6,0x0A },{ KEY_7,0x3F },{ KEY_8,0x08 },{ KEY_9,0x10 },
    { KEY_F1,0x39 },{ KEY_F2,0x3B },{ KEY_F3,0x3C },{ KEY_F4,0x38 },{ KEY_F5,0x3D },
    { KEY_UP,0x32 },{ KEY_DOWN,0x37 },{ KEY_LEFT,0x31 },{ KEY_RIGHT,0x34 },
    { KEY_SPACE,0x36 },{ KEY_TAB,0x13 },{ KEY_ENTER,0x30 },{ KEY_KPENTER,0x30 },{ KEY_ESC,0x33 },
    { KEY_CAPSLOCK,0x21 },
    { KEY_LEFTBRACE,0x20 },{ KEY_RIGHTBRACE,0x28 },{ KEY_SEMICOLON,0x27 },{ KEY_COMMA,0x07 },
    { KEY_DOT,0x2A },{ KEY_SLASH,0x05 },{ KEY_BACKSLASH,0x35 },{ KEY_APOSTROPHE,0x2F },
    { KEY_GRAVE,0x2D },{ KEY_MINUS,0x15 },{ KEY_EQUAL,0x25 },
    { KEY_BACKSPACE,0x31 | WITH_CTRL },{ KEY_DELETE,0x34 | WITH_CTRL },
};

#define KEYS            (sizeof(keyMap) / sizeof(keyMap[0]))

enum { UP,DOWN,LEFT,RIGHT,FIRE };
static const uint8_t joystickKeys[2][5] = {
    { 0x32,0x37,0x31,0x34,0x36 },                                                   // Cursor keys, SPACE
    { 0x38,0x3B,0x39,0x3C,0x3D },                                                   // F4 F2 F1 F3 F5
};
static const uint8_t keypadJoystick[][2] = {                                        // Keypad : directions, as bits
    { KEY_KP8,1 << UP },{ KEY_KP2,1 << DOWN },{ KEY_KP4,1 << LEFT },{ KEY_KP6,1 << RIGHT },
    { KEY_KP7,(1 << UP) | (1 << LEFT) },{ KEY_KP9,(1 << UP) | (1 << RIGHT) },
    { KEY_KP1,(1 << DOWN) | (1 << LEFT) },{ KEY_KP3,(1 << DOWN) | (1 << RIGHT) },
    { KEY_KP0,1 << FIRE },{ KEY_KP5,1 << FIRE }
};

static bool waiting = false;                                                        // For every key to be up
static bool wasDown[KEYS];
static bool joystickWasDown[64];                                                    // The joysticks' keys

/**
 * @brief      A gamepad's directions and fire, as bits (0 if there is none).
 */
static uint8_t _Pad(int player) {
    HIDGAMEPAD *pad = HIDReadGamepad(player);
    if (pad == NULL || !pad->connected) return 0;
    uint8_t bits = 0;
    if (pad->dy < 0) bits |= 1 << UP;
    if (pad->dy > 0) bits |= 1 << DOWN;
    if (pad->dx < 0) bits |= 1 << LEFT;
    if (pad->dx > 0) bits |= 1 << RIGHT;
    if (pad->a || pad->b || pad->x || pad->y) bits |= 1 << FIRE;
    return bits;
}

/**
 * @brief      Reset : no keys down (one held now is sent again when it is pressed again).
 */
void QLKeyboardReset(void) {
    for (unsigned i = 0;i < KEYS;i++) wasDown[i] = true;
    for (int i = 0;i < 64;i++) joystickWasDown[i] = true;
}

/**
 * @brief      See no keys until they are all up, so the QL doesn't get one that closed the menu.
 */
void QLKeyboardWait(void) { waiting = true; }

/**
 * @return     true if any of the keys the QL sees is down.
 */
static bool _AnyDown(void) {
    for (unsigned i = 0;i < KEYS;i++) if (KBDIsUSBKeyDown(keyMap[i][0])) return true;
    for (unsigned i = 0;i < sizeof(keypadJoystick) / sizeof(keypadJoystick[0]);i++) if (KBDIsUSBKeyDown(keypadJoystick[i][0])) return true;
    return false;
}

/**
 * @brief      Each frame : the matrix, and the keys that have gone down, to the IPC.
 */
void QLKeyboardUpdate(void) {
    uint8_t rows[8] = { 0 };
    uint8_t modifiers = 0;
    bool held = false;
    if (waiting && _AnyDown()) { IPCSetKeyboard(rows,false);return; }
    waiting = false;
    for (unsigned i = 0;i < KEYS;i++) {                                             // The matrix, and the modifiers.
        if (!KBDIsUSBKeyDown(keyMap[i][0])) continue;
        uint8_t code = keyMap[i][1] & 0x3F;
        rows[7 - (code >> 3)] |= 1 << (code & 7);
        if ((keyMap[i][1] & WITH_CTRL) != 0) rows[7] |= 1 << QL_CTRL;
        if (code == QL_SHIFT) modifiers |= IPC_SHIFT;
        if (code == QL_CTRL) modifiers |= IPC_CTRL;
        if (code == QL_ALT) modifiers |= IPC_ALT;
        if (code > QL_ALT) held = true;
    }
    for (unsigned i = 0;i < KEYS;i++) {                                             // The keys that have gone down.
        bool down = KBDIsUSBKeyDown(keyMap[i][0]);
        if (down && !wasDown[i] && (keyMap[i][1] & 0x3F) > QL_ALT) {
            IPCPressKey(keyMap[i][1] & 0x3F,modifiers | ((keyMap[i][1] & WITH_CTRL) ? IPC_CTRL : 0));
        }
        wasDown[i] = down;
    }
    uint8_t sticks[2] = { _Pad(0),_Pad(1) };                                        // The joysticks
    for (unsigned i = 0;i < sizeof(keypadJoystick) / sizeof(keypadJoystick[0]);i++) {
        if (KBDIsUSBKeyDown(keypadJoystick[i][0])) sticks[0] |= keypadJoystick[i][1];
    }
    bool joystickDown[64] = { false };
    for (int s = 0;s < 2;s++) {
        for (int b = 0;b < 5;b++) if (sticks[s] & (1 << b)) joystickDown[joystickKeys[s][b]] = true;
    }
    for (int code = 0;code < 64;code++) {
        if (joystickDown[code]) {
            rows[7 - (code >> 3)] |= 1 << (code & 7);
            held = true;
            if (!joystickWasDown[code]) IPCPressKey(code,modifiers);
        }
        joystickWasDown[code] = joystickDown[code];
    }
    IPCSetKeyboard(rows,held);
}
