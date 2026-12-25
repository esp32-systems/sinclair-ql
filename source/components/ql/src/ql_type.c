// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_type.c
//      Purpose :   Typing into the QL (the control link), and whether it is ready for it.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Text is typed a key a frame, each when the QL has read the last, as the QL's keys
//      with SHIFT as needed (the QL's keyboard is laid out as a UK one : SHIFT 2 is @,
//      SHIFT ' is ", the key left of 1 is £ and ~). ` types £, which is the QL's $60.
//      Also :
//
//          $0A     ENTER                   $81-$85     F1-F5
//          $09     TAB                     $86-$89     Up, down, left, right
//          $1B     ESC                     $8A         CTRL + SPACE (break)
//          $08     CTRL + left (delete left)
//
//      Ready : SuperBASIC waiting for a line. The QL has read a key since the reset (F1
//      or F2, answering its question at start up), a second has passed since then, and
//      nothing is being typed.
//

#include "ql_module_local.h"

#define TYPE_MAX        (1024)                                                      // Waiting to be typed, at most
#define READY_FRAMES    (QL_FRAME_HZ)                                               // A second after F1 / F2

#define SHIFT           (0x100)                                                     // With SHIFT, with CTRL
#define CTRL            (0x200)

static uint8_t typing[TYPE_MAX];                                                    // Waiting to be typed
static int typeStart,typeCount;
static int framesSinceAnswer;                                                       // Frames since F1 / F2 was read

//
//      ASCII $20-$7E : the QL's key code, and SHIFT.
//
static const uint16_t ascii[95] = {
    0x36,0x1B|SHIFT,0x2F|SHIFT,0x19|SHIFT,0x3E|SHIFT,0x3A|SHIFT,0x3F|SHIFT,0x2F,        //  !"#$%&'
    0x10|SHIFT,0x0D|SHIFT,0x08|SHIFT,0x25|SHIFT,0x07,0x15,0x2A,0x05,                    // ()*+,-./
    0x0D,0x1B,0x09,0x19,0x3E,0x3A,0x0A,0x3F,0x08,0x10,                                  // 0-9
    0x27|SHIFT,0x27,0x07|SHIFT,0x25,0x2A|SHIFT,0x05|SHIFT,0x09|SHIFT,                   // :;<=>?@
    0x1C|SHIFT,0x2C|SHIFT,0x2B|SHIFT,0x1E|SHIFT,0x0C|SHIFT,0x24|SHIFT,0x26|SHIFT,       // A-G
    0x1A|SHIFT,0x12|SHIFT,0x1F|SHIFT,0x22|SHIFT,0x18|SHIFT,0x2E|SHIFT,0x06|SHIFT,       // H-N
    0x17|SHIFT,0x1D|SHIFT,0x0B|SHIFT,0x14|SHIFT,0x23|SHIFT,0x0E|SHIFT,0x0F|SHIFT,       // O-U
    0x04|SHIFT,0x11|SHIFT,0x03|SHIFT,0x16|SHIFT,0x29|SHIFT,                             // V-Z
    0x20,0x35,0x28,0x0A|SHIFT,0x15|SHIFT,0x2D,                                          // [\]^_`
    0x1C,0x2C,0x2B,0x1E,0x0C,0x24,0x26,0x1A,0x12,0x1F,0x22,0x18,0x2E,0x06,              // a-n
    0x17,0x1D,0x0B,0x14,0x23,0x0E,0x0F,0x04,0x11,0x03,0x16,0x29,                        // o-z
    0x20|SHIFT,0x35|SHIFT,0x28|SHIFT,0x2D|SHIFT                                         // {|}~
};

//
//      $81-$8A : F1-F5, the cursor keys, break.
//
static const uint16_t special[10] = {
    0x39,0x3B,0x3C,0x38,0x3D,0x32,0x37,0x31,0x34,0x36|CTRL
};

/**
 * @brief      A character as a key : its code, and SHIFT and CTRL.
 *
 * @return     -1 if it can't be typed.
 */
static int _Key(uint8_t c) {
    if (c >= 0x20 && c <= 0x7E) return ascii[c - 0x20];
    if (c >= 0x81 && c <= 0x8A) return special[c - 0x81];
    if (c == 0x0A || c == 0x0D) return 0x30;                                        // ENTER
    if (c == 0x09) return 0x13;                                                     // TAB
    if (c == 0x1B) return 0x33;                                                     // ESC
    if (c == 0x08) return 0x31 | CTRL;                                              // CTRL + left
    return -1;
}

/**
 * @brief      Type text, after anything still being typed.
 *
 * @param[in]  text   The characters
 * @param[in]  count  How many
 *
 * @return     false if there is no room for it, or a character can't be typed.
 */
bool QLTypeText(const uint8_t *text,int count) {
    if (typeCount + count > TYPE_MAX) return false;
    for (int i = 0;i < count;i++) {
        if (_Key(text[i]) < 0) return false;
    }
    for (int i = 0;i < count;i++) typing[(typeStart + typeCount++) % TYPE_MAX] = text[i];
    return true;
}

/**
 * @return     How many characters the QL hasn't read yet.
 */
int QLTypingLeft(void) { return typeCount + IPCKeysWaiting(); }

/**
 * @return     true while text is being typed (until the QL has read the last key).
 */
bool QLIsTyping(void) {
    return typeCount > 0 || IPCKeysWaiting() > 0;
}

/**
 * @return     true if SuperBASIC is waiting for a line : F1 or F2 answered, a second
 *             ago, and nothing being typed.
 */
bool QLIsReady(void) {
    return !QLIsStarting() && framesSinceAnswer >= READY_FRAMES && !QLIsTyping();
}

/**
 * @brief      Reset : nothing being typed, not ready.
 */
void QLTypeReset(void) {
    typeStart = typeCount = 0;
    framesSinceAnswer = 0;
}

/**
 * @brief      Each frame : the next key, once the QL has read the last one.
 */
void QLTypeUpdate(void) {
    if (IPCKeysRead() > 0 && framesSinceAnswer < READY_FRAMES) framesSinceAnswer++;
    if (typeCount == 0 || IPCKeysWaiting() > 0) return;
    int key = _Key(typing[typeStart]);
    typeStart = (typeStart + 1) % TYPE_MAX;typeCount--;
    IPCPressKey(key & 0x3F,((key & SHIFT) ? IPC_SHIFT : 0) | ((key & CTRL) ? IPC_CTRL : 0));
}
