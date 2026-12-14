// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ipc_sound.c
//      Purpose :   The IPC's sound : the BEEP generator.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Command 10 starts a sound, with 8 bytes (Minerva's inc/ipcmd names them) :
//
//          0       Pitch 1                 1       Pitch 2
//          2, 3    Interval between steps (grad_x), low byte first
//          4, 5    Duration, low byte first : 0 is for ever
//          6       Step in pitch (grad_y, signed) in bits 7-4, wrap in bits 3-0
//          7       Randomness in bits 7-4, fuzziness in bits 3-0 (each only if bit 3 of
//                  its nibble is set)
//
//      Command 11 stops it. The status's bit 1 is set while it sounds.
//
//      Times are the 8049's : 22917 ticks a second. The output is a square wave, half a
//      cycle ((pitch - 1) mod 256 + 10.6) ticks long, so pitch 1 is about 1081Hz and a
//      higher pitch is a lower note. Every interval, the pitch steps by grad_y from pitch 1
//      towards pitch 2 ; past it, the sweep starts again (wrap times), then runs back.
//      Randomness adds a random amount to each pitch stepped to, fuzziness to each half
//      cycle. These are sQLux's reading of the 8049 (QL_sound.c), not checked against a
//      real QL : the 8049's own program isn't run.
//
//      The sound task (another core, on the board) makes the samples : the IPC hands it
//      each new sound, or a stop, with a sequence number. Whether it is playing (the
//      status) is kept here, in the QL's time : IPCSoundFrame() counts the duration down
//      each frame. So it is right with no sound output, muted, or flat out.
//

#include <stdlib.h>
#include <string.h>
#include "ipc_module.h"
#include "sound_module.h"

#define TICKS           (22917)                                                     // The 8049's, a second
#define LEVEL           (6000)                                                      // The square wave's height
#define FIXED           (65536)                                                     // Ticks in 16.16 fixed point

typedef struct _Beep {
    uint8_t pitch1,pitch2;
    uint32_t interval,duration;
    int step,wrap,randomness,fuzziness;
} BEEP;

static BEEP asked;                                                                  // From the IPC,
static volatile uint32_t askedNumber = 0;                                           // its sequence number
static volatile bool stopAsked = false;
static bool playing = false;                                                        // The status, in the QL's time :
static int64_t playingLeft;                                                         // ticks x 50 to go (0 : for ever)

static uint32_t doneNumber = 0;                                                     // The sound task's own
static BEEP beep;
static bool on = false;
static int rate = 44100;
static uint32_t tickStep;                                                           // Ticks a sample (16.16)
static int64_t halfLeft,stepLeft,soundLeft;                                         // Ticks to go (16.16)
static int pitch,direction,wrapsLeft,randomAdd;
static int16_t level;

// *******************************************************************************************
//
//                                      The IPC's side
//
// *******************************************************************************************

/**
 * @brief      Start a sound : command 10's 8 bytes.
 */
void IPCSoundStart(const uint8_t *p) {
    BEEP b;
    b.pitch1 = p[0];b.pitch2 = p[1];
    b.interval = p[2] | (p[3] << 8);
    b.duration = p[4] | (p[5] << 8);
    b.step = p[6] >> 4;if (b.step > 7) b.step -= 16;
    b.wrap = p[6] & 0x0F;
    b.randomness = p[7] >> 4;b.fuzziness = p[7] & 0x0F;
    asked = b;
    __sync_synchronize();
    askedNumber++;
    playing = true;playingLeft = (int64_t)b.duration * 50;
}

/**
 * @brief      Stop it (command 11, and reset).
 */
void IPCSoundStop(void) {
    stopAsked = true;
    askedNumber++;
    playing = false;
}

/**
 * @brief      Each frame (a 50th of a second of the QL's time) : the duration counted
 *             down, for the status.
 */
void IPCSoundFrame(void) {
    if (playing && playingLeft != 0 && (playingLeft -= TICKS) <= 0) playing = false;
}

bool IPCSoundPlaying(void) {
    return playing;
}

// *******************************************************************************************
//
//                                      The sound task's side
//
// *******************************************************************************************

static int _Random(int nibble) {                                                    // 0, or up to 2^(n-7)
    return (nibble > 7) ? rand() % (1 << (nibble - 7)) : 0;
}

static void _NewHalf(void) {                                                        // A half cycle, in ticks
    int p = ((pitch + randomAdd + 255) % 256);
    halfLeft += (int64_t)((p + 10.6 + _Random(beep.fuzziness)) * FIXED);
}

static void _Begin(void) {
    on = true;
    direction = 1;wrapsLeft = beep.wrap;
    pitch = (beep.step < 0) ? beep.pitch2 : beep.pitch1;
    randomAdd = _Random(beep.randomness);
    soundLeft = (int64_t)beep.duration * FIXED;
    stepLeft = (int64_t)beep.interval * FIXED;
    halfLeft = 0;level = LEVEL;
    _NewHalf();
}

static void _Step(void) {                                                           // Every interval : the next pitch
    if (beep.step == 0) return;
    int low = beep.pitch1 < beep.pitch2 ? beep.pitch1 : beep.pitch2;
    int high = beep.pitch1 < beep.pitch2 ? beep.pitch2 : beep.pitch1;
    int next = pitch + beep.step * direction;
    if (next >= low && next <= high) {
        pitch = next;
    } else if (wrapsLeft > 0 || beep.wrap == 15) {                                  // Again from the start,
        pitch = (beep.step < 0) ? beep.pitch2 : beep.pitch1;
        if (beep.wrap != 15) wrapsLeft--;
    } else {                                                                        // or back the other way.
        direction = -direction;wrapsLeft = beep.wrap;
        next = pitch + beep.step * direction;
        if (next >= low && next <= high) pitch = next;
    }
    randomAdd = _Random(beep.randomness);
}

/**
 * @brief      The sound source : the beeper, on both sides.
 */
static void _Source(int16_t *stereo,int frames) {
    if (askedNumber != doneNumber) {                                                // A new sound, or a stop
        doneNumber = askedNumber;
        __sync_synchronize();
        if (stopAsked) { stopAsked = false;on = false; }
        else { beep = asked;_Begin(); }
    }
    for (int i = 0;i < frames;i++) {
        int16_t s = 0;
        if (on) {
            s = level;
            halfLeft -= tickStep;
            while (halfLeft <= 0) { level = -level;_NewHalf(); }
            if (beep.interval != 0 && (stepLeft -= tickStep) <= 0) {
                stepLeft += (int64_t)beep.interval * FIXED;
                _Step();
            }
            if (beep.duration != 0 && (soundLeft -= tickStep) <= 0) on = false;
        }
        stereo[i * 2] = stereo[i * 2 + 1] = s;
    }
}

/**
 * @brief      Start the sound : the IPC's beeper is what the sound part plays.
 */
void IPCSoundInitialise(void) {
    rate = SNDGetSampleFrequency();
    if (rate <= 0) rate = 44100;
    tickStep = (uint32_t)((int64_t)TICKS * FIXED / rate);
    SNDSetSource(_Source);
}
