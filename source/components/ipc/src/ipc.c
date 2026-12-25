// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ipc.c
//      Purpose :   The QL's IPC (the 8049), emulated at a high level.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The 68008 sends a command (4 bits), then its parameters, then reads the reply : all a
//      bit at a time, high bit first, each transfer a bit each way. The 8049 ignores the bit
//      it is sent while it replies (Minerva sends whatever is left in its register then),
//      and what it sends back while it is being sent to is ignored. So the two only keep
//      step if both know how long each command's parameters and reply are :
//
//      Command                 Parameters      Reply
//      0       ?               -               -
//      1       Status          -               8 bits
//      2-5     Open, close SER1 and SER2 -     -
//      6, 7    Read SER1, SER2 -               8 bits count, then that many bytes
//      8       Read keyboard   -               4 bits : keys (0-7), bit 3 a key held ;
//                                              then each key, 4 bits modifiers, 8 bits code
//      9       KEYROW          4 bits row      8 bits
//      10      Sound           64 bits         -
//      11      Kill sound      -               -
//      12      ?               4 bits          -
//      13      Baud rate       4 bits          -
//      14      Random          -               16 bits
//      15      Test            8 bits          8 bits
//

#include <stdlib.h>
#include "ipc_module.h"

#define STATUS_KEY      (0x01)                                                      // Status bits : keys, or one held,
#define STATUS_SOUND    (0x02)                                                      // sound playing
#define STATUS_SER1     (0x10)                                                      // bytes received on SER1 (SER2 0x20)
#define SERIAL_MAX      (64)                                                        // Bytes received, waiting to be read
#define SERIAL_REPLY    (24)                                                        // At most this many in each reply (the
                                                                                    // ROMs read when they have room for 25)
#define KEYS_MAX        (16)                                                        // Keys waiting to be read
#define KEYS_REPLY      (7)                                                         // At most this many in each reply
#define START_POLLS     (50)                                                        // The start key : a second after
                                                                                    // the first status (JS throws away a
                                                                                    // key read before its question is up,
                                                                                    // half a second after the first). The
                                                                                    // QL sets it from its speed : the same
                                                                                    // CPU work at any speed.

static const uint8_t parameterBits[16] = { 0,0,0,0,0,0,0,0,0,4,64,0,4,4,0,8 };

static enum { COMMAND,PARAMETERS,REPLY } state;
static uint8_t command;
static int bitsWanted,bitsHad;                                                      // Command or parameters coming in
static uint8_t in[8];                                                               // (high bit first)
static uint8_t reply[32];                                                           // The reply going out
static int replyBits,replyAt;

static uint8_t keyboard[8];                                                         // KEYROW's rows
static bool keyHeld;
static uint8_t keys[KEYS_MAX][2];                                                   // Modifiers, code
static int keyCount,keyStart;
static struct { bool open;uint8_t data[SERIAL_MAX];int count,start; } serial[2];    // SER1, SER2 : received
static int startKey = -1;
static int polls;                                                                   // Status commands since it started
static int startPolls = START_POLLS;
static bool started;                                                                // The driver ROM has started
static uint32_t keysRead;                                                           // Keys the QL has read since the reset

/**
 * @brief      Reset : waiting for a command, no keys waiting.
 */
void IPCReset(void) {
    state = COMMAND;
    bitsWanted = 4;bitsHad = 0;in[0] = 0;
    keyCount = keyStart = 0;
    polls = 0;keysRead = 0;started = false;
    for (int i = 0;i < 2;i++) { serial[i].open = false;serial[i].count = 0; }
    IPCSoundStop();
}

/**
 * @return     How many more bytes can be received on SER1 or SER2 (0 or 1) : none if the
 *             QL hasn't opened it.
 */
int IPCSerialRoom(int port) {
    return serial[port].open ? SERIAL_MAX - serial[port].count : 0;
}

/**
 * @brief      A byte received on SER1 or SER2 (0 or 1) : lost if there is no room.
 */
void IPCSerialReceive(int port,uint8_t byte) {
    if (IPCSerialRoom(port) == 0) return;
    serial[port].data[(serial[port].start + serial[port].count++) % SERIAL_MAX] = byte;
}

/**
 * @return     Keys waiting for the QL to read them.
 */
int IPCKeysWaiting(void) {
    return keyCount;
}

/**
 * @return     Keys the QL has read since the reset : the first answers the F1 / F2
 *             question.
 */
uint32_t IPCKeysRead(void) {
    return keysRead;
}

/**
 * @brief      The keyboard as it is now : the matrix, and whether a key (not SHIFT, CTRL
 *             or ALT) is held, so the QL repeats it.
 *
 * @param[in]  rows  KEYROW's rows 0-7 : the key code (7 - row) * 8 + column is bit column
 * @param[in]  held  A key is held
 */
void IPCSetKeyboard(const uint8_t rows[8],bool held) {
    for (int i = 0;i < 8;i++) keyboard[i] = rows[i];
    keyHeld = held;
}

/**
 * @brief      A key has been pressed : it waits for the QL to read it.
 *
 * @param[in]  code       The key code
 * @param[in]  modifiers  IPC_SHIFT, IPC_CTRL, IPC_ALT
 *
 * @return     false if there is no room for it.
 */
bool IPCPressKey(uint8_t code,uint8_t modifiers) {
    if (keyCount == KEYS_MAX) return false;
    int i = (keyStart + keyCount++) % KEYS_MAX;
    keys[i][0] = modifiers;keys[i][1] = code;
    return true;
}

/**
 * @brief      A key pressed a second after the QL first asks for the status : F1
 *             or F2, to answer the start up question.
 *
 * @param[in]  code  The key code, or -1 for none.
 */
void IPCSetStartKey(int code) {
    startKey = code;
}

/**
 * @brief      The ROM has started (the driver ROM, after Toolkit II, before the QL asks
 *             F1 or F2) : the start key is pressed a second from now, never before. A
 *             key pressed while a ROM was starting was lost.
 */
void IPCRestartStartKey(void) {
    polls = 0;started = true;
}

/**
 * @brief      How many polls (frames) after starting the start key is pressed : the
 *             QL's start takes CPU work, so a slower CPU needs more frames.
 */
void IPCSetStartPolls(int n) {
    startPolls = (n > 0) ? n : 1;
}

/**
 * @brief      Add bits to the reply, high bit first.
 */
static void _Reply(uint32_t value,int bits) {
    while (bits-- > 0) {
        int byte = replyBits >> 3,bit = 7 - (replyBits & 7);
        if (bit == 7) reply[byte] = 0;
        reply[byte] |= ((value >> bits) & 1) << bit;
        replyBits++;
    }
}

/**
 * @brief      Do a command, its parameters in in[] : make its reply.
 */
static void _Command(void) {
    replyBits = replyAt = 0;
    switch (command) {
        case 1:                                                                     // Status
            if (++polls == startPolls && started && startKey >= 0) IPCPressKey(startKey,0);
            _Reply(((keyCount > 0 || keyHeld) ? STATUS_KEY : 0) | (IPCSoundPlaying() ? STATUS_SOUND : 0) |
                   (serial[0].count > 0 ? STATUS_SER1 : 0) | (serial[1].count > 0 ? STATUS_SER1 << 1 : 0),8);
            break;
        case 2:case 3:                                                              // Open SER1, SER2
            serial[command - 2].open = true;serial[command - 2].count = 0;
            break;
        case 4:case 5:                                                              // Close them
            serial[command - 4].open = false;serial[command - 4].count = 0;
            break;
        case 6:case 7: {                                                            // Read what they have received
            int p = command - 6,n = serial[p].count < SERIAL_REPLY ? serial[p].count : SERIAL_REPLY;
            _Reply(n,8);
            while (n-- > 0) {
                _Reply(serial[p].data[serial[p].start],8);
                serial[p].start = (serial[p].start + 1) % SERIAL_MAX;serial[p].count--;
            }
            break;
        }
        case 8: {                                                                   // The keyboard
            int n = keyCount < KEYS_REPLY ? keyCount : KEYS_REPLY;
            _Reply(n | (keyHeld ? 8 : 0),4);
            while (n-- > 0) {
                _Reply(keys[keyStart][0],4);_Reply(keys[keyStart][1],8);
                keyStart = (keyStart + 1) % KEYS_MAX;keyCount--;keysRead++;
            }
            break;
        }
        case 10:                                                                    // Start a sound (ipc_sound.c)
            IPCSoundStart(in);
            break;
        case 11:                                                                    // Stop it
            IPCSoundStop();
            break;
        case 9:                                                                     // KEYROW
            _Reply(keyboard[(in[0] >> 4) & 7],8);
            break;
        case 14:                                                                    // A random number
            _Reply(rand() & 0xFFFF,16);
            break;
        case 15:                                                                    // Test : the byte, inverted.
            _Reply(~in[0] & 0xFF,8);
            break;
    }
    state = (replyBits > 0) ? REPLY : COMMAND;
    bitsWanted = 4;bitsHad = 0;in[0] = 0;
}

/**
 * @brief      One transfer on the link : a bit from the 68008, and one back.
 *
 * @param[in]  bit   The 68008's bit
 *
 * @return     The 8049's bit.
 */
uint8_t IPCLink(uint8_t bit) {
    if (state == REPLY) {                                                           // Replying : the bit sent is ignored.
        uint8_t out = (reply[replyAt >> 3] >> (7 - (replyAt & 7))) & 1;
        if (++replyAt == replyBits) state = COMMAND;
        return out;
    }
    int byte = bitsHad >> 3,shift = 7 - (bitsHad & 7);
    if (shift == 7) in[byte] = 0;
    in[byte] |= (bit & 1) << shift;
    if (++bitsHad < bitsWanted) return 1;
    if (state == COMMAND) {
        command = in[0] >> 4;
        if (parameterBits[command] != 0) {
            state = PARAMETERS;
            bitsWanted = parameterBits[command];bitsHad = 0;
            return 1;
        }
    }
    _Command();
    return 1;
}
