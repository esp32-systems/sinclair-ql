// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu_operations.h
//      Purpose :   68000 operations used by the handlers : shifts and rotates, BCD,
//                  multiply and divide, the status register.
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Included by cpu_execute.h. Each takes the size in bits (8, 16 or 32), which is a
//      constant where it is called, so the compiler makes a version for each.
//
//      The BCD flags (V, and N, which Motorola leaves undefined) follow the 68000's own
//      logic, as worked out by Flamewing (the "68000 BCD" tests). The divide timings are
//      Jorge Cwik's exact ones ("Exact 68000 DIVU/DIVS timing").
//

#pragma once

#define _MASKOF(bits)       ((uint32_t)(((uint64_t)1 << (bits)) - 1))
#define _SIGNOF(bits)       ((uint32_t)1 << ((bits) - 1))

static inline void _NZ(uint32_t r,int bits) {
    cpu68k.n = (r >> (bits - 1)) & 1;
    cpu68k.z = (r & _MASKOF(bits)) == 0;
}

// *******************************************************************************************
//
//                      Shifts and rotates : d is the value, n the count (0-63)
//
// *******************************************************************************************

static inline uint32_t _ASL(uint32_t d,uint32_t n,int bits) {
    uint32_t mask = _MASKOF(bits),r = d;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else if (n < (uint32_t)bits) {
        r = (d << n) & mask;
        cpu68k.x = cpu68k.c = (d >> (bits - n)) & 1;
        uint64_t top = (uint64_t)mask & ~((uint64_t)mask >> (n + 1));               // The top n+1 bits : all the same, or V.
        uint64_t t = d & top;
        cpu68k.v = (t != 0 && t != top);
    } else {
        r = 0;
        cpu68k.x = cpu68k.c = (n == (uint32_t)bits) ? (d & 1) : 0;
        cpu68k.v = (d & mask) != 0;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _ASR(uint32_t d,uint32_t n,int bits) {
    uint32_t mask = _MASKOF(bits),r = d;
    int64_t sd = (d & _SIGNOF(bits)) ? (int64_t)(d | ~(uint64_t)mask) : (int64_t)d;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else if (n < (uint32_t)bits) {
        cpu68k.x = cpu68k.c = (sd >> (n - 1)) & 1;
        r = (uint32_t)(sd >> n) & mask;
    } else {                                                                        // At or past the size : C and X
        cpu68k.x = cpu68k.c = (sd < 0);                                             // are the sign (the last bit out).
        r = (sd < 0) ? mask : 0;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _LSL(uint32_t d,uint32_t n,int bits) {
    uint32_t mask = _MASKOF(bits),r = d;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else if (n <= (uint32_t)bits) {
        cpu68k.x = cpu68k.c = (d >> (bits - n)) & 1;
        r = (uint32_t)((uint64_t)d << n) & mask;
    } else {
        cpu68k.x = cpu68k.c = 0;r = 0;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _LSR(uint32_t d,uint32_t n,int bits) {
    uint32_t r = d;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else if (n <= (uint32_t)bits) {
        cpu68k.x = cpu68k.c = (d >> (n - 1)) & 1;
        r = (uint32_t)((uint64_t)d >> n);
    } else {
        cpu68k.x = cpu68k.c = 0;r = 0;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _ROL(uint32_t d,uint32_t n,int bits) {
    uint32_t mask = _MASKOF(bits),r = d,k = n % bits;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else {
        if (k != 0) r = ((d << k) | (d >> (bits - k))) & mask;
        cpu68k.c = r & 1;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _ROR(uint32_t d,uint32_t n,int bits) {
    uint32_t mask = _MASKOF(bits),r = d,k = n % bits;
    cpu68k.v = 0;
    if (n == 0) {
        cpu68k.c = 0;
    } else {
        if (k != 0) r = ((d >> k) | (d << (bits - k))) & mask;
        cpu68k.c = (r >> (bits - 1)) & 1;
    }
    _NZ(r,bits);
    return r;
}

static inline uint32_t _ROXL(uint32_t d,uint32_t n,int bits) {
    uint32_t w = bits + 1,k = n % w;
    uint64_t wmask = ((uint64_t)1 << w) - 1;
    uint64_t v = ((uint64_t)cpu68k.x << bits) | d;
    if (k != 0) v = ((v << k) | (v >> (w - k))) & wmask;
    cpu68k.x = cpu68k.c = (v >> bits) & 1;
    cpu68k.v = 0;
    uint32_t r = (uint32_t)v & _MASKOF(bits);
    _NZ(r,bits);
    return r;
}

static inline uint32_t _ROXR(uint32_t d,uint32_t n,int bits) {
    uint32_t w = bits + 1,k = n % w;
    uint64_t wmask = ((uint64_t)1 << w) - 1;
    uint64_t v = ((uint64_t)cpu68k.x << bits) | d;
    if (k != 0) v = ((v >> k) | (v << (w - k))) & wmask;
    cpu68k.x = cpu68k.c = (v >> bits) & 1;
    cpu68k.v = 0;
    uint32_t r = (uint32_t)v & _MASKOF(bits);
    _NZ(r,bits);
    return r;
}

// *******************************************************************************************
//
//                              BCD : bytes, X in and out, Z only cleared
//
// *******************************************************************************************

//
//      The bytes are added (or subtracted) in binary, then each digit is put right by 6 :
//      when it went past 9, or borrowed. The flags, and what digits above 9 give, are the
//      68000's own (SingleStepTests has them).
//
static inline uint32_t _BCDFlags(int result,bool carry,bool overflow) {
    cpu68k.x = cpu68k.c = carry;
    cpu68k.v = overflow;
    cpu68k.n = (result >> 7) & 1;
    if ((result & 0xFF) != 0) cpu68k.z = 0;
    return result & 0xFF;
}

static inline uint32_t _ABCD(uint32_t s,uint32_t d) {
    int units = (s & 0x0F) + (d & 0x0F) + cpu68k.x;
    int binary = s + d + cpu68k.x,result = binary;
    if (units > 9) result += 0x06;
    if (binary > 0x99) result += 0x60;
    return _BCDFlags(result,binary > 0x99,!(binary & 0x80) && (result & 0x80)); // V : bit 7 put on
}

static inline uint32_t _SBCD(uint32_t s,uint32_t d) {
    int units = (int)(d & 0x0F) - (int)(s & 0x0F) - cpu68k.x;
    int binary = (int)d - (int)s - cpu68k.x,result = binary;
    if (units < 0) result -= 0x06;
    if (binary < 0) result -= 0x60;
    return _BCDFlags(result,result < 0,(binary & 0x80) && !(result & 0x80)); // V : bit 7 taken off
}

// *******************************************************************************************
//
//                                  Multiply and divide
//
// *******************************************************************************************

//
//      The result into Dn, and the cycles : 38 + 2 for each 1 in the source (MULU), or each
//      change between adjacent bits of the source with a 0 below it (MULS).
//
static inline uint32_t _MULU(uint32_t s,uint32_t d) {
    uint32_t r = (s & 0xFFFF) * (d & 0xFFFF);
    _NZ(r,32);cpu68k.v = cpu68k.c = 0;
    CYC(38 + 2 * __builtin_popcount(s & 0xFFFF));
    return r;
}

static inline uint32_t _MULS(uint32_t s,uint32_t d) {
    uint32_t r = (uint32_t)((int32_t)(int16_t)s * (int32_t)(int16_t)d);
    _NZ(r,32);cpu68k.v = cpu68k.c = 0;
    uint32_t t = (s & 0xFFFF) << 1;
    CYC(38 + 2 * __builtin_popcount((t ^ (t >> 1)) & 0xFFFF));
    return r;
}

//
//      Divide Dn by s (16 bits) : false if s is zero (the caller takes the exception).
//      Overflow sets V and leaves Dn as it was.
//
static inline bool _DIVU(uint32_t s,uint32_t *dn) {
    s &= 0xFFFF;
    if (s == 0) return false;
    uint32_t dividend = *dn;
    cpu68k.c = 0;
    if ((dividend >> 16) >= s) {                                                    // Overflow : N and Z unchanged
        cpu68k.v = 1;
        CYC(10);
        return true;
    }
    uint32_t q = dividend / s,rem = dividend % s;
    *dn = (rem << 16) | q;
    _NZ(q,16);cpu68k.v = 0;
    uint32_t cycles = 38,hdivisor = s << 16,t = dividend;                           // Cwik's timing
    for (int i = 0;i < 15;i++) {
        uint32_t old = t;
        t <<= 1;
        if (old & 0x80000000) {
            t -= hdivisor;
        } else {
            cycles += 2;
            if (t >= hdivisor) { t -= hdivisor;cycles--; }
        }
    }
    CYC(cycles * 2);
    return true;
}

static inline bool _DIVS(uint32_t s,uint32_t *dn) {
    int32_t divisor = (int16_t)s,dividend = (int32_t)*dn;
    if (divisor == 0) return false;
    cpu68k.c = 0;
    uint32_t cycles = (dividend < 0) ? 7 : 6;                                       // Cwik's timing
    uint32_t adividend = (dividend < 0) ? -(uint32_t)dividend : (uint32_t)dividend;
    uint32_t adivisor = (divisor < 0) ? -(uint32_t)divisor : (uint32_t)divisor;
    int64_t q = (int64_t)dividend / divisor,rem = (int64_t)dividend % divisor;
    if (q > 32767 || q < -32768) {                                                  // Overflow : N and Z unchanged
        cpu68k.v = 1;
        CYC((cycles + 2) * 2);
        return true;
    }
    uint32_t aquot = adividend / adivisor;
    cycles += 55;
    if (divisor >= 0) cycles += (dividend >= 0) ? -1 : 1;
    for (int i = 0;i < 15;i++) {
        if (!(aquot & 0x8000)) cycles++;
        aquot = (aquot << 1) & 0xFFFF;
    }
    CYC(cycles * 2);
    *dn = ((uint32_t)(rem & 0xFFFF) << 16) | ((uint32_t)q & 0xFFFF);
    _NZ((uint32_t)q,16);cpu68k.v = 0;
    return true;
}
