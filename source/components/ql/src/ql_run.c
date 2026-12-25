// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_run.c
//      Purpose :   Running the QL in real time, or faster.
//      Date :      25th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame is a 50th of a second, and the next is due that long after the last was. Starting up, the
//      ROM tests the memory, which takes seconds, so the QL is flat out until that is done.
//
//      One that is late is still run, but isn't drawn, though 10 a second always are. If it is very late
//      it starts again from now. Faster than real, only as many are drawn as can be seen. While it is
//      paused (control.py) nothing runs, but for the frames RUN asked for.
//

#include "ql_module.h"
#include "common_module.h"
#include "commit.h"                                                                 // BUILD_COMMIT (made by the build)
#include "sound_module.h"

#define SEEN_US         (16000)                                                     // Faster than real, one is only drawn this often.
#define ALWAYS_US       (100000)                                                    // However late, one is drawn this often.
#define VERY_LATE       (10)                                                        // Frames

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first
static bool drawNext = false;                                                       // Whatever else, draw the next
static uint64_t nextTime = 0;                                                       // When the next is due
static uint32_t framesRun = 0,framesDrawn = 0;

//
//      Flat out it is silent, as the sound would be too fast.
//
static void _StartAgain(void) {
    SNDMute(paused || speed == 0);
    nextTime = COMClockMicroseconds();
}

void QLStartClock(void) { _StartAgain(); }

void QLSetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > QL_MAX_SPEED) ? QL_MAX_SPEED : times;
    _StartAgain();
}

int QLGetSpeed(void) { return speed; }

void QLPause(bool on) {
    paused = on;framesLeft = 0;
    _StartAgain();
}

bool QLIsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void QLRunFrames(uint32_t frames) { QLPause(true);framesLeft = frames; }

uint32_t QLFramesLeft(void) { return framesLeft; }
uint32_t QLGetFrameCount(void) { return framesRun; }
uint32_t QLGetFramesDrawn(void) { return framesDrawn; }
void QLDrawNextFrame(void) { drawNext = true; }

static uint64_t _FrameClock(void) { return (uint64_t)framesRun * QL_FRAME_US; }

/**
 * @brief      Make every run the same, for tests : the date is fixed, and its seconds are 50 frames.
 */
void QLUseFrameClock(void) {
    ZX8302SetClockSource(_FrameClock);
    ZX8302SetClock(QLFixedTime());
}

const char *QLBuildCommit(void) { return BUILD_COMMIT; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool QLUpdate(void) {
    static uint64_t lastDrawn = 0;
    static bool wasFast = false;
    if (paused && framesLeft == 0) return false;
    const uint64_t now = COMClockMicroseconds();
    const bool fast = (speed == 0 || QLIsStarting());                         // Chosen, or needed
    if (wasFast && !fast) _StartAgain();
    wasFast = fast;
    bool draw = true;
    if (!fast) {
        const uint64_t frame = QL_FRAME_US / speed;
        if (now < nextTime) return false;
        if (now - nextTime > frame * VERY_LATE) _StartAgain();
        else draw = now - nextTime < frame || now - lastDrawn >= ALWAYS_US;
    }
    if (fast || speed != 1) draw = now - lastDrawn >= SEEN_US;
    if (drawNext) { drawNext = false;draw = true; }
    if (draw) { lastDrawn = now;framesDrawn++; }
    QLRunFrame(draw);
    if (!fast) nextTime += QL_FRAME_US / speed;
    framesRun++;
    if (framesLeft != 0) framesLeft--;
    return true;
}
