// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ql_goldcard.c
//      Purpose :   The Gold Card's registers ($1C000-$1C0FF) and RAM ($1C100-$1FFFF).
//      Date :      16th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      documents/goldcard.md has the details. Offsets from $1C000 :
//
//          $00-$3C     The clock : 16 registers 4 bytes apart, each a digit in bits 7-4.
//                      $00 control ($50 stop, $10 go, $30 : $3C is the settings).
//          $60         Write : the RAM in, the ROMs out (running)
//          $64         Write : the ROMs in (starting)
//          $80         Floppy status : always $80 (no controller answering)
//          $E0         Bit 7 changes at each read (a delay loop waits on it)
//
//      Anything else reads 0, and writes to it are ignored.
//

#include <string.h>
#include "ql_module_local.h"

#define RTC_CONTROL     (0)                                                         // The clock's registers
#define RTC_TENTHS      (1)
#define RTC_SECONDS     (2)                                                         // (units, then tens)
#define RTC_MINUTES     (4)
#define RTC_HOURS       (6)
#define RTC_DAYS        (8)
#define RTC_MONTHS      (10)
#define RTC_YEARS       (12)                                                        // From 1961
#define RTC_WEEKDAY     (14)
#define RTC_SETTING     (15)                                                        // Bit 0 24 hours, bit 1 pm

#define CONTROL_STOP    (0x40)
#define CONTROL_CONFIG  (0x20)                                                      // $3C : the settings kept in it

static uint8_t *ram;                                                                // The 2MB, by address
static uint8_t control = 0x10;                                                      // The clock's control
static uint8_t held[16];                                                            // The digits, stopped
static uint8_t setting = 1;                                                         // 24 hours
static uint8_t config;                                                              // The card's settings (bits 7-4)
static uint32_t clockBase;                                                          // clockBase seconds at
static uint64_t clockAt;                                                            // clockAt microseconds
static bool toggle;                                                                 // $1C0E0 bit 7

static bool _Leap(int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); }
static const int monthDays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };

/**
 * @brief      The time now, as the clock's digits (seconds since the start of 1961).
 */
static void _Digits(uint8_t *d) {
    uint32_t t = clockBase + (uint32_t)((COMClockMicroseconds() - clockAt) / 1000000);
    uint32_t days = t / 86400,s = t % 86400;
    int hours = s / 3600,minutes = s / 60 % 60,seconds = s % 60;
    int weekday = days % 7;                                                         // 1st January 1961 : Sunday (0)
    int year = 1961;
    while (days >= (uint32_t)(_Leap(year) ? 366 : 365)) days -= _Leap(year) ? 366 : 365,year++;
    int month = 0;
    while (days >= (uint32_t)(monthDays[month] + (month == 1 && _Leap(year)))) days -= monthDays[month] + (month == 1 && _Leap(year)),month++;
    bool pm = hours >= 12;
    if (!(setting & 1)) { hours %= 12;if (hours == 0) hours = 12; }
    int values[6] = { seconds,minutes,hours,(int)days + 1,month + 1,(year - 1961) % 100 };
    for (int i = 0;i < 6;i++) { d[RTC_SECONDS + i * 2] = values[i] % 10;d[RTC_SECONDS + i * 2 + 1] = values[i] / 10; }
    d[RTC_CONTROL] = control >> 4;d[RTC_TENTHS] = 0;d[RTC_WEEKDAY] = weekday;
    d[RTC_SETTING] = (setting & 0xD) | ((pm && !(setting & 1)) ? 2 : 0);
}

/**
 * @brief      Start the clock from the digits written while it was stopped.
 */
static void _Start(void) {
    int value[6];
    for (int i = 0;i < 6;i++) value[i] = held[RTC_SECONDS + i * 2 + 1] * 10 + held[RTC_SECONDS + i * 2];
    setting = held[RTC_SETTING];
    int hours = value[2];
    if (!(setting & 1)) { hours %= 12;if (setting & 2) hours += 12; }
    int year = 1961 + value[5],month = value[4] < 1 ? 1 : (value[4] > 12 ? 12 : value[4]);
    uint32_t days = 0;
    for (int y = 1961;y < year;y++) days += _Leap(y) ? 366 : 365;
    for (int m = 1;m < month;m++) days += monthDays[m - 1] + (m == 2 && _Leap(year));
    days += (value[3] > 0 ? value[3] - 1 : 0);
    clockBase = days * 86400u + hours * 3600 + value[1] * 60 + value[0];
    clockAt = COMClockMicroseconds();
}

/**
 * @brief      Set up : the clock from the time now (it keeps going through resets).
 */
void QLGoldCardInitialise(uint8_t *memory) {
    ram = memory;
    clockBase = QLLocalTime();clockAt = COMClockMicroseconds();
}

void QLGoldCardReset(void) {
    toggle = false;
}

uint8_t QLGoldCardRead(uint32_t address) {
    uint32_t offset = address - 0x1C000;
    if (offset >= 0x100) return ram[address];
    if (offset < 0x40) {
        int r = offset >> 2;
        if (r == RTC_SETTING && (control & CONTROL_CONFIG)) return config;
        if (r == RTC_CONTROL) return control;
        uint8_t d[16];
        if (control & CONTROL_STOP) memcpy(d,held,16); else _Digits(d);
        return d[r] << 4;
    }
    if (offset == 0x80) return 0x80;
    if (offset == 0xE0) { toggle = !toggle;return toggle ? 0x80 : 0x00; }
    return 0x00;
}

void QLGoldCardWrite(uint32_t address,uint8_t data) {
    uint32_t offset = address - 0x1C000;
    if (offset >= 0x100) { ram[address] = data;return; }
    if (offset < 0x40) {
        int r = offset >> 2;
        if (r == RTC_CONTROL) {
            if ((data & CONTROL_STOP) && !(control & CONTROL_STOP)) _Digits(held);  // Stopped : the digits held,
            if (!(data & CONTROL_STOP) && (control & CONTROL_STOP)) _Start();       // started : the time set.
            control = data;
        } else if (r == RTC_SETTING && (control & CONTROL_CONFIG)) {
            config = data & 0xF0;
        } else if (control & CONTROL_STOP) {
            held[r] = data >> 4;
        }
        return;
    }
    if (offset == 0x60) { QLGoldCardMap(true);QLRestarting(); }                    // The RAM test again : flat out.
    if (offset == 0x64) QLGoldCardMap(false);
}
