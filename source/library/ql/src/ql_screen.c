// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_screen.c
//      Purpose :   The QL's screen as text (the control link's SCREEN), by matching it
//                  against the ROM's font.
//      Date :      14th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The QL draws characters as bitmaps, anywhere, in any colours. So the screen shown
//      is searched for them : at every place, a cell 6 pixels across and 9 down (the 10th
//      row of a character is blank) with two colours in it, one making a character of the
//      ROM's font, is a character there.
//      That is the default size : CSIZE 0,0 in mode 4. In mode 8 (CSIZE 2,0, 12 of mode
//      4's pixels across), the cell is 6 of mode 8's pixels, so the search is the same.
//
//      The font is found in the ROM : its first character ($1F), the count less one
//      ($60), then 9 bytes a character, 6 pixels in bits 7-2. It is at $B5AE in Minerva
//      1.98 and $AD9A in JS. Characters $80-$BF (the second font) are not found.
//
//      Places can match falsely : half of one character and half of the next, a '-' a
//      line too high read as '_'. So the matches are taken best first : the line with
//      the most matches, and in it those in step (x mod 6) with the most, then the rest.
//      A match is dropped if it overlaps one taken.
//
//      The text is the lines found, top first, each character at its x / 6 : those of
//      side by side windows are on the same line if they line up.
//

#include <stdlib.h>
#include <string.h>
#include "ql_module_local.h"

#define CELL_W          (6)                                                         // A character, in pixels
#define CELL_H          (9)                                                         // (The 10th row, blank, isn't
                                                                                    // looked at : the cursor can be there.)
#define FONT_FIRST      (0x1F)                                                      // The font's characters
#define FONT_COUNT      (0x61)
#define MAX_MATCHES     (8192)                                                      // Matches looked at, at most
#define WIDTH_MAX       (512)

typedef struct _Match {
    uint16_t x;
    uint8_t y,character;
} MATCH;

static uint64_t glyphs[FONT_COUNT];                                                 // Each character, a bit a pixel
static uint8_t glyphCharacters[FONT_COUNT];                                         // (sorted, for searching)
static int glyphCount = 0;
static uint32_t fontAddress = 0;                                                    // Where it was found (0 : not)

static uint8_t rows[CELL_H][WIDTH_MAX];                                             // The last 9 lines, a colour a pixel

// *******************************************************************************************
//
//                                          The font
//
// *******************************************************************************************

/**
 * @return     true if a font starts there : $1F, $60, a blank space, characters $20-$7E
 *             not blank.
 */
static bool _IsFont(uint32_t a) {
    if (QLRead(a) != FONT_FIRST || QLRead(a + 1) != FONT_COUNT - 1) return false;
    uint32_t space = a + 2 + (0x20 - FONT_FIRST) * 9;
    for (int i = 0;i < 9;i++) if (QLRead(space + i) != 0) return false;
    for (int c = 0x21;c < 0x7F;c++) {
        bool any = false;
        for (int i = 0;i < 9;i++) any |= (QLRead(space + (c - 0x20) * 9 + i) != 0);
        if (!any) return false;
    }
    return true;
}

static int _CompareGlyphs(const void *a,const void *b) {
    uint64_t x = glyphs[*(const uint8_t *)a],y = glyphs[*(const uint8_t *)b];
    return (x > y) - (x < y);
}

/**
 * @brief      Find the ROM's font (again if the ROM has changed), and make the glyphs.
 *
 * @return     false if there is none.
 */
static bool _FindFont(void) {
    if (fontAddress != 0 && _IsFont(fontAddress)) return true;
    fontAddress = 0;
    for (uint32_t a = 0;a < QL_ROM_SIZE - 2 - FONT_COUNT * 9 && fontAddress == 0;a++) {
        if (_IsFont(a)) fontAddress = a;
    }
    if (fontAddress == 0) return false;
    static uint64_t unsorted[FONT_COUNT];
    static uint8_t order[FONT_COUNT];
    glyphCount = 0;
    for (int c = FONT_FIRST;c < FONT_FIRST + FONT_COUNT;c++) {                      // A cell : 9 rows.
        uint64_t g = 0;
        for (int row = 0;row < 9;row++) {
            uint8_t b = QLRead(fontAddress + 2 + (c - FONT_FIRST) * 9 + row);
            for (int col = 0;col < CELL_W;col++) if (b & (0x80 >> col)) g |= 1ull << (row * CELL_W + col);
        }
        if (g == 0) continue;                                                       // (The space isn't looked for.)
        unsorted[glyphCount] = g;order[glyphCount] = glyphCount;glyphCharacters[glyphCount++] = c;
    }
    memcpy(glyphs,unsorted,sizeof(glyphs));                                         // Sorted by the bits.
    qsort(order,glyphCount,1,_CompareGlyphs);
    uint8_t characters[FONT_COUNT];
    for (int i = 0;i < glyphCount;i++) { glyphs[i] = unsorted[order[i]];characters[i] = glyphCharacters[order[i]]; }
    memcpy(glyphCharacters,characters,glyphCount);
    return true;
}

/**
 * @return     Where the ROM's font is ($1F, $60, then 9 bytes a character), 0 if there is
 *             none : for the drive menu.
 */
uint32_t QLFontAddress(void) {
    return _FindFont() ? fontAddress : 0;
}

/**
 * @return     The character with those bits, 0 if none.
 */
static uint8_t _FindGlyph(uint64_t bits) {
    int low = 0,high = glyphCount - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        if (glyphs[mid] == bits) return glyphCharacters[mid];
        if (glyphs[mid] < bits) low = mid + 1; else high = mid - 1;
    }
    return 0;
}

// *******************************************************************************************
//
//                                      The screen
//
// *******************************************************************************************

/**
 * @brief      A line of the screen shown, as a colour a pixel.
 *
 * @param[in]  y       The line
 * @param[in]  mode8   Mode 8 (256 pixels), not mode 4 (512)
 * @param      out     The colours
 */
static void _DecodeLine(int y,uint32_t base,bool mode8,uint8_t *out) {
    uint32_t a = base + y * ZX8301_LINE_BYTES;
    for (int w = 0;w < ZX8301_LINE_BYTES / 2;w++) {
        uint8_t high = QLRead(a++),low = QLRead(a++);
        if (mode8) {                                                                // Green, flash ; red, blue.
            for (int p = 0;p < 4;p++) {
                *out++ = ((high >> 5) & 4) | ((low >> 6) & 3);
                high <<= 2;low <<= 2;
            }
        } else {                                                                    // Green ; red.
            for (int p = 0;p < 8;p++) {
                *out++ = ((high >> 6) & 2) | (low >> 7);
                high <<= 1;low <<= 1;
            }
        }
    }
}

/**
 * @return     The character in the cell at x, its top line at rows[top] : 0 if none.
 */
static uint8_t _MatchCell(int x,int top) {
    uint8_t first = rows[top][x],other = 0xFF;
    uint64_t mask = 0;                                                              // The pixels of the first colour
    for (int row = 0;row < CELL_H;row++) {
        const uint8_t *p = rows[(top + row) % CELL_H] + x;
        for (int col = 0;col < CELL_W;col++) {
            if (p[col] == first) {
                mask |= 1ull << (row * CELL_W + col);
            } else {
                if (other == 0xFF) other = p[col];
                else if (p[col] != other) return 0;                                 // Three colours : not a character.
            }
        }
    }
    if (other == 0xFF) return 0;                                                    // One colour : blank.
    uint8_t c = _FindGlyph(mask);                                                   // The first colour the ink,
    if (c == 0) c = _FindGlyph(~mask & ((1ull << (CELL_W * CELL_H)) - 1));          // or the paper.
    return c;
}

static int lineScore[ZX8301_LINES];                                                 // Matches on each line
static uint8_t linePhase[ZX8301_LINES];                                             // Their most common x mod 6

static int _CompareMatches(const void *a,const void *b) {                          // The best first
    const MATCH *m = a,*n = b;
    if (lineScore[m->y] != lineScore[n->y]) return lineScore[n->y] - lineScore[m->y];
    if (m->y != n->y) return m->y - n->y;
    bool mIn = (m->x % CELL_W == linePhase[m->y]),nIn = (n->x % CELL_W == linePhase[n->y]);
    if (mIn != nIn) return nIn - mIn;
    return m->x - n->x;
}

static int _CompareText(const void *a,const void *b) {                             // Top first, then left
    const MATCH *m = a,*n = b;
    return (m->y != n->y) ? m->y - n->y : m->x - n->x;
}

/**
 * @brief      The screen as text : lines ending with $0A.
 *
 * @param      buffer  The text (ended with a zero)
 * @param[in]  size    Its size
 *
 * @return     The characters in it, or -1 if there is no font in the ROM.
 */
int QLScreenText(char *buffer,int size) {
    buffer[0] = '\0';
    if (!_FindFont()) return -1;
    uint8_t control = ZX8301Control();
    if (control & ZX8301_BLANK) return 0;
    bool mode8 = (control & ZX8301_MODE8) != 0;
    int width = mode8 ? 256 : 512;
    uint32_t base = (control & ZX8301_SCREEN) ? ZX8301_SCREEN1 : ZX8301_SCREEN0;
    MATCH *matches = malloc(MAX_MATCHES * sizeof(MATCH));
    uint8_t *used = calloc(ZX8301_LINES * WIDTH_MAX / 8,1);                         // Pixels taken by a match
    if (matches == NULL || used == NULL) { free(matches);free(used);return -1; }

    int count = 0;                                                                  // Every match.
    for (int y = 0;y < CELL_H - 1;y++) _DecodeLine(y,base,mode8,rows[y]);
    for (int y = 0;y + CELL_H <= ZX8301_LINES;y++) {
        _DecodeLine(y + CELL_H - 1,base,mode8,rows[(y + CELL_H - 1) % CELL_H]);
        int phases[CELL_W] = { 0 };
        lineScore[y] = 0;
        for (int x = 0;x + CELL_W <= width && count < MAX_MATCHES;x++) {
            uint8_t c = _MatchCell(x,y % CELL_H);
            if (c == 0) continue;
            matches[count++] = (MATCH){ .x = x,.y = y,.character = c };
            lineScore[y]++;phases[x % CELL_W]++;
        }
        linePhase[y] = 0;
        for (int p = 1;p < CELL_W;p++) if (phases[p] > phases[linePhase[y]]) linePhase[y] = p;
    }

    qsort(matches,count,sizeof(MATCH),_CompareMatches);                             // The best first, those
    int taken = 0;                                                                  // overlapping them dropped.
    for (int i = 0;i < count;i++) {
        MATCH *m = &matches[i];
        bool clear = true;
        for (int row = 0;row < CELL_H && clear;row++) {
            for (int col = 0;col < CELL_W && clear;col++) {
                int bit = (m->y + row) * WIDTH_MAX + m->x + col;
                if (used[bit >> 3] & (1 << (bit & 7))) clear = false;
            }
        }
        if (!clear) continue;
        for (int row = 0;row < CELL_H;row++) {
            for (int col = 0;col < CELL_W;col++) {
                int bit = (m->y + row) * WIDTH_MAX + m->x + col;
                used[bit >> 3] |= 1 << (bit & 7);
            }
        }
        matches[taken++] = *m;
    }

    qsort(matches,taken,sizeof(MATCH),_CompareText);                                // The text.
    int length = 0,column = 0;
    for (int i = 0;i < taken && length < size - 2;i++) {
        if (i > 0 && matches[i].y != matches[i-1].y) { buffer[length++] = '\n';column = 0; }
        int want = (matches[i].x + CELL_W / 2) / CELL_W;
        while (column < want && length < size - 2) { buffer[length++] = ' ';column++; }
        buffer[length++] = matches[i].character;column++;
    }
    if (taken > 0) buffer[length++] = '\n';
    buffer[length] = '\0';
    free(matches);free(used);
    return length;
}
