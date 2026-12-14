// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      zx8301.c
//      Purpose :   The ZX8301 : the QL's video.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "zx8301_module.h"
#include "display_module.h"

#define OUT_WIDTH       (512 * 2)                                                   // Pixels doubled across, tripled
#define OUT_LINES       (3)                                                         // down (the QL's 4:3 shape), filling
#define OUT_HEIGHT      (ZX8301_LINES * OUT_LINES)                                  // the display.
#define OUT_X           ((DSP_WIDTH - OUT_WIDTH) / 2)
#define OUT_Y           ((DSP_HEIGHT - OUT_HEIGHT) / 2)
#define FLASH_FRAMES    (25)                                                        // Flashing changes every half second.

uint8_t zx8301Written[2 * ZX8301_LINES];

static const uint8_t *screens;                                                      // $20000-$2FFFF
static uint8_t control;                                                             // The display control register
static bool skipDrawing = false;
static bool flashOn = false;                                                        // Flashing pixels shown as the background
static int flashFrames = 0;

//
//      The 8 colours, as the display wants them (blue, green, red in memory). The colour
//      number is green, red, blue (bits 2-0) : 0 black, 1 blue, 2 red ... 7 white.
//
static const uint8_t colours[8][3] = {
    { 0x00,0x00,0x00 },{ 0xFF,0x00,0x00 },{ 0x00,0x00,0xFF },{ 0xFF,0x00,0xFF },
    { 0x00,0xFF,0x00 },{ 0xFF,0xFF,0x00 },{ 0x00,0xFF,0xFF },{ 0xFF,0xFF,0xFF }
};

/**
 * @brief      Set up the ZX8301.
 *
 * @param[in]  screenMemory  The 64K of RAM at $20000, both screens.
 */
void ZX8301Initialise(const uint8_t *screenMemory) {
    screens = screenMemory;
    ZX8301Reset();
}

/**
 * @brief      Reset : mode 4, screen 0, shown. (The ZX8301 has no reset line, but this is
 *             how the QL starts.) Everything is drawn again.
 */
void ZX8301Reset(void) {
    control = 0;
    flashOn = false;flashFrames = 0;
    ZX8301RedrawAll();
}

/**
 * @brief      Write the display control register ($18063).
 */
void ZX8301Write(uint8_t data) {
    uint8_t changed = (control ^ data) & (ZX8301_BLANK | ZX8301_MODE8 | ZX8301_SCREEN);
    control = data;
    if (changed != 0) ZX8301RedrawAll();
}

uint8_t ZX8301Control(void) {
    return control;
}

/**
 * @brief      Draw every line again, at the next frame.
 */
void ZX8301RedrawAll(void) {
    memset(zx8301Written,1,sizeof(zx8301Written));
}

/**
 * @brief      Don't draw (when running flat out) : the lines written are drawn when it
 *             draws again.
 */
void ZX8301SkipDrawing(bool skip) {
    skipDrawing = skip;
}

/**
 * @brief      Mode 4 : a word is 8 pixels, green in the high byte, red in the low, the
 *             leftmost pixel in bit 7. Each pixel is 2 wide.
 */
static void _Mode4(const uint8_t *data,uint8_t *out) {
    for (int w = 0;w < ZX8301_LINE_BYTES / 2;w++) {
        uint8_t green = *data++,red = *data++;
        for (int p = 0;p < 8;p++) {
            int c = ((green >> 5) & 4) | ((red >> 6) & 2);                          // Green and red, so 0, 2, 4, 6
            if (c == 6) c = 7;                                                      // (both : white).
            const uint8_t *rgb = colours[c];
            out[0] = out[3] = rgb[0];out[1] = out[4] = rgb[1];out[2] = out[5] = rgb[2];
            out += 6;
            green <<= 1;red <<= 1;
        }
    }
}

/**
 * @brief      Mode 8 : a word is 4 pixels, green and flash in the high byte, red and blue
 *             in the low, the leftmost pixel in bits 7-6. Each pixel is 4 wide.
 *
 *             A pixel with the flash bit set starts flashing along the line, or ends it.
 *             While it is flashing, and when flashing is on, the pixels are shown in the
 *             colour of the pixel that started it (the background).
 */
static void _Mode8(const uint8_t *data,uint8_t *out) {
    bool flashing = false;
    int background = 0;
    for (int w = 0;w < ZX8301_LINE_BYTES / 2;w++) {
        uint8_t high = *data++,low = *data++;
        for (int p = 0;p < 4;p++) {
            int c = ((high >> 5) & 4) | ((low >> 6) & 2) | ((low >> 6) & 1);
            if (high & 0x40) {                                                      // Flash bit : start or end.
                if (!flashing) background = c;
                flashing = !flashing;
                if (flashOn) c = background;
            } else if (flashing && flashOn) {
                c = background;
            }
            const uint8_t *rgb = colours[c];
            for (int i = 0;i < 4;i++) { out[0] = rgb[0];out[1] = rgb[1];out[2] = rgb[2];out += 3; }
            high <<= 2;low <<= 2;
        }
    }
}

/**
 * @brief      Draw a line, if its RAM has been written since it was last drawn (or
 *             everything is to be drawn).
 *
 * @param[in]  line  The line, 0-255
 */
void ZX8301DrawLine(int line) {
    if (skipDrawing) return;
    int index = ((control & ZX8301_SCREEN) ? ZX8301_LINES : 0) + line;
    if (!zx8301Written[index]) return;
    zx8301Written[index] = 0;
    uint8_t *row = DSPRowBuffer();
    uint8_t *out = row + OUT_X * DSP_BYTES_PER_PIXEL;
    if (control & ZX8301_BLANK) {
        memset(out,0,OUT_WIDTH * DSP_BYTES_PER_PIXEL);
    } else if (control & ZX8301_MODE8) {
        _Mode8(screens + index * ZX8301_LINE_BYTES,out);
    } else {
        _Mode4(screens + index * ZX8301_LINE_BYTES,out);
    }
    DSPRowOutput(row,OUT_X * DSP_BYTES_PER_PIXEL,OUT_WIDTH * DSP_BYTES_PER_PIXEL,OUT_Y + line * OUT_LINES,OUT_LINES);
}

/**
 * @brief      The end of a frame : flashing changes every FLASH_FRAMES frames, and mode 8's
 *             lines are drawn again when it does.
 */
void ZX8301EndFrame(void) {
    if (++flashFrames < FLASH_FRAMES) return;
    flashFrames = 0;
    flashOn = !flashOn;
    if (control & ZX8301_MODE8) ZX8301RedrawAll();
}
