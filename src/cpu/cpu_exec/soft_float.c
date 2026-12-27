/*
 *  TOPPERS athrill
 *     Athrill is a CPU emulator. Athrill was developed to easily
 *     execute and debug embedded programs on virtual microcomputer.
 *
 *  Copyright (C) 2019 by Center for Embedded Computing Systems
 *                          Graduate School of Informatics, Nagoya Univ., JAPAN
 *  Copyright (C) 2019 by ESM, Inc.
 *
 *
 *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
 *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
 *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
 *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
 *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
 *      スコード中に含まれていること．
 *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
 *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
 *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
 *      の無保証規定を掲載すること．
 *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
 *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
 *      と．
 *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
 *        作権表示，この利用条件および下記の無保証規定を掲載すること．
 *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
 *        報告すること．
 *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
 *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
 *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
 *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
 *      免責すること．
 *
 *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
 *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
 *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
 *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
 *  の責任を負わない．
 *
 *  $Id$
 */
#include "soft_float.h"

#define SIGN 0x80000000u
#define INF  0x7f800000u
#define NAN32 0x7fc00000u
#define TOP (UINT64_C(1) << 62)

typedef struct {
    uint32_t sig;
    int exponent;
    bool negative;
} Number;

static Number unpack(uint32_t bits)
{
    int field = (bits >> 23) & 255;
    uint32_t sig = bits & 0x7fffff;
    if (field) sig |= 0x800000;
    return (Number){sig, field ? field - 127 : -126, (bits & SIGN) != 0};
}

static uint32_t magnitude(uint32_t bits)
{
    return bits & ~SIGN;
}

static bool signaling(uint32_t bits)
{
    return magnitude(bits) > INF && magnitude(bits) < NAN32;
}

/* The operands passed here include zero for unused slots. */
static SfResult inputs(SfConfig cfg, uint32_t *a, uint32_t *b, uint32_t *c)
{
    uint32_t *args[] = {a, b, c};
    uint32_t flags = 0;
    bool nan = false;
    for (unsigned i = 0; i < 3; ++i) {
        uint32_t x = *args[i];
        if (magnitude(x) > INF) {
            nan = true;
            if (signaling(x)) flags |= SF_V;
        } else if (magnitude(x) && magnitude(x) < 0x800000) {
            if (!cfg.fs) return (SfResult){0, SF_E};
            *args[i] &= SIGN;
            flags |= SF_IF;
        }
    }
    if (nan) return (SfResult){NAN32, flags};
    return (SfResult){0, flags ? SF_IF | SF_I : 0};
}

static uint64_t sticky_shift(uint64_t x, unsigned n)
{
    if (!n) return x;
    if (n >= 64) return x != 0;
    return (x >> n) | ((x << (64 - n)) != 0);
}

static bool away(SfRound mode, bool negative)
{
    return mode == (negative ? SF_RM : SF_RP);
}

static bool increment(SfRound mode, bool negative, uint64_t whole, uint64_t tail, uint64_t half)
{
    if (!tail) return false;
    if (mode != SF_RN) return away(mode, negative);
    return tail > half || (tail == half && (whole & 1));
}

/* A nonzero significand represents sig * 2^(exponent-62). */
static SfResult pack(SfConfig cfg, bool negative, int exponent, uint64_t sig,
                     uint32_t flags, bool half, bool subtract)
{
    unsigned fraction = half ? 10 : 23;
    int bias = half ? 15 : 127;
    uint32_t sign = negative ? (half ? 0x8000 : SIGN) : 0;
    if (!sig) return (SfResult){sign, flags};
    if (sig >= 2 * TOP) {
        sig = sticky_shift(sig, 1);
        ++exponent;
    }
    if (sig < TOP) {
        for (unsigned n = 32; n; n /= 2) {
            if (sig < (TOP >> (n - 1))) {
                sig <<= n;
                exponent -= n;
            }
        }
    }
    if (exponent < 1 - bias) {
        if (!cfg.fs) return (SfResult){0, SF_E | (flags & SF_IF)};
        /* G3KH 6.1.11 also rounds an exact quarter minimum up after subtraction. */
        bool near = cfg.mode == SF_RN && cfg.fn &&
            (exponent == -bias || (subtract && exponent == -bias - 1 && sig == TOP));
        bool normal = near || away(cfg.mode, negative);
        return (SfResult){sign | ((uint32_t)normal << fraction), flags | SF_U | SF_I};
    }
    unsigned shift = 62 - fraction;
    uint64_t whole = sig >> shift;
    uint64_t tail = sig & ((UINT64_C(1) << shift) - 1);
    if (tail) flags |= SF_I;
    if (increment(cfg.mode, negative, whole, tail, UINT64_C(1) << (shift - 1))) {
        ++whole;
        if (whole == (2u << fraction)) {
            whole >>= 1;
            ++exponent;
        }
    }
    if (exponent > bias) {
        uint32_t inf = (2 * bias + 1) << fraction;
        bool infinite = cfg.mode == SF_RN || away(cfg.mode, negative);
        return (SfResult){sign | (inf - !infinite), flags | SF_O | SF_I};
    }
    return (SfResult){sign | (((exponent + bias - 1) << fraction) + whole), flags};
}

/* The exact product has at most 48 bits. With leading bits at 62, a gap
 * of at most one preserves every bit through cancellation. For larger
 * gaps the sum retains bit 61 or higher, so a sticky low bit suffices.
 * Bit 63 accommodates the carry. */
static SfResult sum(SfConfig cfg, Number a, uint64_t sig, Number b, uint32_t flags,
                    bool subtract)
{
    uint64_t other = (uint64_t)b.sig << 39;
    if (!sig) a.exponent = b.exponent;
    if (!other) b.exponent = a.exponent;
    if (a.exponent < b.exponent) {
        sig = sticky_shift(sig, b.exponent - a.exponent);
        a.exponent = b.exponent;
    } else {
        other = sticky_shift(other, a.exponent - b.exponent);
    }
    bool negative = a.negative;
    if (a.negative == b.negative) {
        sig += other;
    } else if (sig == other) {
        negative = cfg.mode == SF_RM;
        sig = 0;
    } else if (sig < other) {
        negative = b.negative;
        sig = other - sig;
    } else {
        sig -= other;
    }
    return pack(cfg, negative, a.exponent, sig, flags, false, subtract);
}

SfResult sf_add(SfConfig cfg, uint32_t a, uint32_t b, bool subtract)
{
    uint32_t zero = 0;
    SfResult r = inputs(cfg, &a, &b, &zero);
    if (r.bits || (r.flags & SF_E)) return r;
    if (subtract) b ^= SIGN;
    if (magnitude(a) == INF || magnitude(b) == INF) {
        if (magnitude(a) == INF && magnitude(b) == INF && a != b)
            return (SfResult){NAN32, SF_V};
        return (SfResult){magnitude(a) == INF ? a : b, r.flags};
    }
    Number x = unpack(a);
    return sum(cfg, x, (uint64_t)x.sig << 39, unpack(b), r.flags, subtract || (b & SIGN));
}

static SfResult product(SfConfig cfg, uint32_t a, uint32_t b, uint32_t c,
                        bool fused, bool subtract)
{
    SfResult r = inputs(cfg, &a, &b, &c);
    if (r.bits || (r.flags & SF_E)) return r;
    if (subtract) c ^= SIGN;
    uint32_t sign = (a ^ b) & SIGN;
    if (magnitude(a) == INF || magnitude(b) == INF) {
        if (!magnitude(a) || !magnitude(b) || (magnitude(c) == INF && (c ^ sign) != INF))
            return (SfResult){NAN32, SF_V | (r.flags & SF_IF)};
        return (SfResult){sign | INF, r.flags};
    }
    if (magnitude(c) == INF) return (SfResult){c, r.flags};
    Number x = unpack(a), y = unpack(b);
    uint64_t sig = (uint64_t)x.sig * y.sig;
    x.negative = sign != 0;
    x.exponent += y.exponent;
    if (sig >= (UINT64_C(1) << 47)) {
        sig <<= 15;
        ++x.exponent;
    } else {
        sig <<= 16;
    }
    if (!fused) return pack(cfg, x.negative, x.exponent, sig, r.flags, false, false);
    return sum(cfg, x, sig, unpack(c), r.flags, subtract || (c & SIGN));
}

SfResult sf_mul(SfConfig cfg, uint32_t a, uint32_t b)
{
    return product(cfg, a, b, 0, false, false);
}

SfResult sf_fma(SfConfig cfg, uint32_t a, uint32_t b, uint32_t c, bool subtract)
{
    return product(cfg, a, b, c, true, subtract);
}

SfResult sf_div(SfConfig cfg, uint32_t a, uint32_t b)
{
    uint32_t zero = 0;
    SfResult r = inputs(cfg, &a, &b, &zero);
    if (r.bits || (r.flags & SF_E)) return r;
    uint32_t sign = (a ^ b) & SIGN;
    uint32_t x = magnitude(a), y = magnitude(b);
    if ((!x && !y) || (x == INF && y == INF))
        return (SfResult){NAN32, SF_V | (r.flags & SF_IF)};
    if (x == INF) return (SfResult){sign | INF, r.flags};
    if (!y) return (SfResult){sign | INF, SF_Z | (r.flags & SF_IF)};
    if (!x || y == INF) return (SfResult){sign, r.flags};
    Number n = unpack(a), d = unpack(b);
    uint64_t numerator = (uint64_t)n.sig << 31;
    uint64_t sig = (numerator / d.sig) << 31;
    sig |= numerator % d.sig != 0;
    return pack(cfg, sign != 0, n.exponent - d.exponent, sig, r.flags, false, false);
}

/* Hardware approximates the two reciprocals. Use one correctly rounded
 * result and mark every normal input inexact, even for powers of two. */
SfResult sf_recip(SfConfig cfg, uint32_t a)
{
    SfResult r = sf_div(cfg, 0x3f800000, a);
    if (magnitude(a) >= 0x800000 && magnitude(a) < INF && !(r.flags & SF_E))
        r.flags |= SF_I;
    return r;
}

SfResult sf_sqrt(SfConfig cfg, uint32_t a, bool reciprocal)
{
    uint32_t b = 0, c = 0;
    SfResult r = inputs(cfg, &a, &b, &c);
    if (r.bits || (r.flags & SF_E)) return r;
    if (!magnitude(a)) {
        if (reciprocal) return (SfResult){a | INF, SF_Z | (r.flags & SF_IF)};
        return (SfResult){a, r.flags};
    }
    if (a & SIGN) return (SfResult){NAN32, SF_V};
    if (a == INF) return (SfResult){reciprocal ? 0 : INF, 0};
    Number x = unpack(a);
    if (x.exponent % 2) {
        x.sig <<= 1;
        --x.exponent;
    }
    int exponent = x.exponent / 2;
    uint64_t square = (uint64_t)x.sig << 37;
    bool remainder = false;
    if (reciprocal) {
        /* floor(2^83 / sig), with the division split at bit 23. */
        uint64_t high = UINT64_C(1) << 60;
        uint64_t low = (high % x.sig) << 23;
        square = ((high / x.sig) << 23) + low / x.sig;
        remainder = low % x.sig != 0;
        exponent = -exponent;
    }
    uint64_t root = 0;
    for (uint64_t bit = UINT64_C(1) << 30; bit; bit >>= 1) {
        uint64_t trial = root | bit;
        if (trial * trial <= square) root = trial;
    }
    uint64_t sig = (root << 32) | (root * root != square || remainder);
    return pack(cfg, false, exponent, sig, reciprocal ? SF_I : 0, false, false);
}

static uint32_t order(uint32_t bits)
{
    return bits & SIGN ? ~bits : bits | SIGN;
}

SfResult sf_minmax(uint32_t a, uint32_t b, bool maximum)
{
    if (signaling(a) || signaling(b)) return (SfResult){NAN32, SF_V};
    if (magnitude(a) > INF) return (SfResult){magnitude(b) > INF ? NAN32 : b, 0};
    if (magnitude(b) > INF) return (SfResult){a, 0};
    return (SfResult){(order(a) > order(b)) == maximum ? a : b, 0};
}

SfResult sf_compare(uint32_t a, uint32_t b, unsigned condition)
{
    if (magnitude(a) > INF || magnitude(b) > INF) {
        bool invalid = (condition & 8) || signaling(a) || signaling(b);
        return (SfResult){condition & 1, invalid ? SF_V : 0};
    }
    bool equal = a == b || !magnitude(a | b);
    unsigned relation = equal ? 2 : order(a) < order(b) ? 4 : 0;
    return (SfResult){(condition & relation) != 0, 0};
}

SfResult sf_from_int(SfConfig cfg, uint64_t bits, bool wide, bool uns)
{
    uint64_t mask = wide ? UINT64_MAX : UINT32_MAX;
    bool negative = !uns && (bits & ((mask >> 1) + 1));
    uint64_t sig = (negative ? -bits : bits) & mask;
    return pack(cfg, negative, 62, sig, 0, false, false);
}

SfResult sf_to_int(SfConfig cfg, uint32_t bits, bool wide, bool uns)
{
    uint32_t b = 0, c = 0;
    SfResult r = inputs(cfg, &bits, &b, &c);
    if (r.flags & SF_E) return r;
    Number x = unpack(bits);
    uint64_t mask = wide ? UINT64_MAX : UINT32_MAX;
    uint64_t max = uns ? mask : mask >> 1;
    uint64_t min = uns ? 0 : max + 1;
    uint32_t invalid = SF_V | (r.flags & SF_IF);
    if (magnitude(bits) > INF || (uns && x.negative && x.sig))
        return (SfResult){min, invalid};
    if (x.exponent >= (wide ? 64 : 32))
        return (SfResult){x.negative ? min : max, invalid};
    uint64_t value = x.sig;
    if (x.exponent >= 23) {
        value <<= x.exponent - 23;
    } else {
        uint64_t scaled = sticky_shift(value << 2, 23 - x.exponent);
        value = scaled >> 2;
        if (scaled & 3) r.flags |= SF_I;
        if (increment(cfg.mode, x.negative, value, scaled & 3, 2)) ++value;
    }
    if (value > (x.negative ? min : max))
        return (SfResult){x.negative ? min : max, invalid};
    return (SfResult){(x.negative ? -value : value) & mask, r.flags};
}

SfResult sf_to_half(SfConfig cfg, uint32_t bits)
{
    uint32_t b = 0, c = 0;
    SfResult r = inputs(cfg, &bits, &b, &c);
    if (r.flags & SF_E) return r;
    if (r.bits) return (SfResult){0x7e00, r.flags};
    if (magnitude(bits) == INF) return (SfResult){((bits >> 16) & 0x8000) | 0x7c00, 0};
    Number x = unpack(bits);
    return pack(cfg, x.negative, x.exponent, (uint64_t)x.sig << 39, r.flags, true, false);
}

SfResult sf_from_half(uint32_t bits)
{
    uint32_t sign = (bits & 0x8000) << 16;
    unsigned field = (bits >> 10) & 31;
    uint32_t sig = bits & 1023;
    if (field == 31) {
        if (!sig) return (SfResult){sign | INF, 0};
        return (SfResult){NAN32, sig & 512 ? 0 : SF_V};
    }
    if (field) sig |= 1024;
    return pack((SfConfig){SF_RN, true, false}, sign != 0, field ? (int)field - 15 : -14,
                (uint64_t)sig << 52, 0, false, false);
}
