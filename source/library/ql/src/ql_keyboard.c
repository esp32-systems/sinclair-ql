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

#include "ql_module_local.h"
#include "keyboard_module.h"
#include "usb_keycodes.h"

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

static bool wasDown[KEYS];

/**
 * @brief      Reset : no keys down (one held now is sent again when it is pressed again).
 */
void QLKeyboardReset(void) {
    for (unsigned i = 0;i < KEYS;i++) wasDown[i] = true;
}

/**
 * @brief      Each frame : the matrix, and the keys that have gone down, to the IPC.
 */
void QLKeyboardUpdate(void) {
    uint8_t rows[8] = { 0 };
    uint8_t modifiers = 0;
    bool held = false;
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
    IPCSetKeyboard(rows,held);
}
