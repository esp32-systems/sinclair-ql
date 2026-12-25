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
//      Times are in the 8049's ticks, 22917 a second. The output is a square wave, half a
//      cycle ((pitch - 1) mod 256 + 10.6) ticks long, so pitch 1 is about 1081Hz and a
//      higher pitch is a lower note.
//
//      The sweep is a ladder of pitches, |grad_y| apart, from pitch 1 towards pitch 2 (from
//      pitch 2 towards pitch 1 if grad_y is negative). Every interval it goes one rung on.
//      Off the end, it does the same run again, wrap times (15 : for ever), then turns
//      round. A grad_y of -8 is different : it goes down 8 each time through all 256
//      pitches. Randomness adds a random amount to the pitch at each interval, fuzziness to
//      each half cycle.
//
//      How the 8049 behaves (the tick, the 10.6, the sweep) was learnt from sQLux
//      (QL_sound.c). The code is our own. It isn't checked against a real QL, and the
//      8049's own program isn't run.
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
#define HALF_EXTRA      (694681)                                                    // 10.6 ticks, in that
#define NEVER           (INT64_MAX)
#define WRAP_FOREVER    (15)
#define STEP_ALL        (-8)                                                        // grad_y : through every pitch

typedef struct _Beep {
    uint8_t pitch1,pitch2;
    uint32_t interval,duration;
    int step,wrap,randomness,fuzziness;
} BEEP;

static uint8_t parameters[8];                                                       // The last sound's, as they came
static BEEP asked;                                                                  // From the IPC,
static volatile uint32_t askedNumber = 0;                                           // its sequence number
static volatile bool stopAsked = false;
static bool playing = false;                                                        // The status, in the QL's time :
static int64_t playingLeft;                                                         // ticks x 50 to go (0 : for ever)

//
//      The sound task's own : what it is playing. Times are ticks since the sound started,
//      in 16.16 fixed point.
//
static uint32_t doneNumber = 0;                                                     // The last of askedNumber's it did
static BEEP beep;
static bool on = false;
static bool high;                                                                   // Which half of the cycle
static uint32_t sampleTime;                                                         // A sample
static int64_t now,flipTime,stepTime,endTime;                                       // Now, and what is next
static int rung,rungs,climb;                                                        // The sweep : where, the last, +1 or -1
static int runsLeft;                                                                // and runs before it turns round
static int pitch,randomPitch;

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
    memcpy(parameters,p,8);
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

/**
 * @brief      The last sound started : command 10's 8 bytes.
 */
void IPCSoundGet(uint8_t p[8]) { memcpy(p,parameters,8); }

bool IPCSoundPlaying(void) {
    return playing;
}

// *******************************************************************************************
//
//                                      The sound task's side
//
// *******************************************************************************************

//
//      Randomness or fuzziness : none below 8, then 0-1, 0-3, 0-7 ... 0-255.
//
static int _Random(int amount) {
    return (amount & 8) ? rand() & ((2 << (amount & 7)) - 1) : 0;
}

//
//      How long the next half cycle is.
//
static int64_t _HalfCycle(void) {
    uint8_t ticks = pitch + randomPitch + _Random(beep.fuzziness) - 1;              // (mod 256)
    return (int64_t)ticks * FIXED + HALF_EXTRA;
}

static void _Begin(const BEEP *b) {
    beep = *b;
    on = high = true;
    pitch = (beep.step < 0) ? beep.pitch2 : beep.pitch1;                            // The bottom of the ladder
    rungs = (beep.step == 0) ? 0 : abs(beep.pitch2 - beep.pitch1) / abs(beep.step);
    rung = 0;climb = 1;runsLeft = beep.wrap;
    randomPitch = 0;                                                                // (None in the first pitch.)
    now = 0;
    flipTime = _HalfCycle();
    stepTime = (beep.interval == 0) ? NEVER : (int64_t)beep.interval * FIXED;
    endTime = (beep.duration == 0) ? NEVER : (int64_t)beep.duration * FIXED;
}

//
//      An interval has passed : the next pitch.
//
static void _Step(void) {
    randomPitch = _Random(beep.randomness);
    if (beep.step == STEP_ALL) { pitch = (pitch + STEP_ALL) & 0xFF;return; }
    if (rungs == 0) return;                                                         // No sweep
    if (rung != (climb > 0 ? rungs : 0)) {
        rung += climb;
    } else if (runsLeft > 0) {                                                      // The same run again
        rung = (climb > 0) ? 0 : rungs;
        if (runsLeft != WRAP_FOREVER) runsLeft--;
    } else {                                                                        // Turn round
        climb = -climb;rung += climb;
        runsLeft = beep.wrap;
    }
    int from = (beep.step < 0) ? beep.pitch2 : beep.pitch1,to = beep.pitch1 + beep.pitch2 - from;
    pitch = from + (to < from ? -rung : rung) * abs(beep.step);
}

/**
 * @brief      The sound source : the beeper, on both sides.
 */
static void _Source(int16_t *stereo,int frames) {
    if (askedNumber != doneNumber) {                                                // A new sound, or a stop
        doneNumber = askedNumber;
        __sync_synchronize();
        if (stopAsked) { stopAsked = false;on = false; }
        else _Begin(&asked);
    }
    for (int i = 0;i < frames;i++) {
        int16_t sample = on ? (high ? LEVEL : -LEVEL) : 0;
        stereo[i * 2] = stereo[i * 2 + 1] = sample;
        if (!on) continue;
        now += sampleTime;
        for (;now >= flipTime;flipTime += _HalfCycle()) high = !high;
        if (now >= stepTime) { _Step();stepTime += (int64_t)beep.interval * FIXED; }
        if (now >= endTime) on = false;
    }
}

/**
 * @brief      Start the sound : the IPC's beeper is what the sound part plays.
 */
void IPCSoundInitialise(void) {
    int rate = SNDGetSampleFrequency();
    if (rate <= 0) rate = 44100;
    sampleTime = (uint32_t)((int64_t)TICKS * FIXED / rate);
    SNDSetSource(_Source);
}
