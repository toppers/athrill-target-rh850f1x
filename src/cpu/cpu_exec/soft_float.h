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
#ifndef RH850_SOFT_FLOAT_H
#define RH850_SOFT_FLOAT_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { SF_RN, SF_RZ, SF_RP, SF_RM } SfRound;
typedef struct {
    SfRound mode;
    bool fs, fn;
} SfConfig;

enum {
    SF_I = 1, SF_U = 2, SF_O = 4, SF_Z = 8, SF_V = 16, SF_E = 32,
    SF_IF = 1 << 22
};

typedef struct {
    uint64_t bits;
    uint32_t flags;
} SfResult;

SfResult sf_add(SfConfig cfg, uint32_t a, uint32_t b, bool subtract);
SfResult sf_mul(SfConfig cfg, uint32_t a, uint32_t b);
SfResult sf_div(SfConfig cfg, uint32_t a, uint32_t b);
SfResult sf_fma(SfConfig cfg, uint32_t a, uint32_t b, uint32_t c, bool subtract);
SfResult sf_sqrt(SfConfig cfg, uint32_t a, bool reciprocal);
SfResult sf_recip(SfConfig cfg, uint32_t a);
SfResult sf_minmax(uint32_t a, uint32_t b, bool maximum);
SfResult sf_compare(uint32_t a, uint32_t b, unsigned condition);
SfResult sf_from_int(SfConfig cfg, uint64_t bits, bool wide, bool uns);
SfResult sf_to_int(SfConfig cfg, uint32_t bits, bool wide, bool uns);
SfResult sf_to_half(SfConfig cfg, uint32_t bits);
SfResult sf_from_half(uint32_t bits);

#endif
