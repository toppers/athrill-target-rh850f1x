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
#ifndef _CPU_FPU_OPS_H_
#define _CPU_FPU_OPS_H_

#include "target_cpu.h"

typedef float float32;
typedef double float64;

#define FLOAT_SIGN_BIT_POS		31
#define FLOAT_SIGN_BIT_PTRN		(1U << FLOAT_SIGN_BIT_POS)
#define FLOAT_SIGN_BIT_MASK		~(1U << FLOAT_SIGN_BIT_POS)
#define GET_FLOAT_SIGN_BIT_VALUE(x) ( (((FLOAT_SIGN_BIT_PTRN) & (x).binary) != 0) ? 1U : 0U )
#define FLOAT_SIGN_BIT_SET(x)	\
do {	\
	(x).binary |= FLOAT_SIGN_BIT_PTRN;	\
} while (0)

#define FLOAT_SIGN_BIT_CLR(x)	\
do {	\
	(x).binary &= FLOAT_SIGN_BIT_MASK;	\
} while (0)

#define DOUBLE_SIGN_BIT_POS		FLOAT_SIGN_BIT_POS
#define DOUBLE_SIGN_BIT_PTRN	FLOAT_SIGN_BIT_PTRN
#define DOUBLE_SIGN_BIT_MASK		FLOAT_SIGN_BIT_MASK
#define GET_DOUBLE_SIGN_BIT_VALUE(x) ( (((DOUBLE_SIGN_BIT_PTRN) & (x).binary[1]) != 0) ? 1U : 0U )
#define DOUBLE_SIGN_BIT_SET(x)	\
do {	\
	(x).binary[1] |= DOUBLE_SIGN_BIT_PTRN;	\
} while (0)

#define DOUBLE_SIGN_BIT_CLR(x)	\
do {	\
	(x).binary[1] &= DOUBLE_SIGN_BIT_MASK;	\
} while (0)


#define FLOAT_EXP_BIT_POS_START		30
#define FLOAT_EXP_BIT_POS_END		23
#define FLOAT_EXP_BIT_MASK			0x7F800000
#define FLOAT_EXP_BIAS_VALUE		((sint16)127)
#define GET_FLOAT_EXP_VALUE(x) 		( (sint16)( ((FLOAT_EXP_BIT_MASK & (x).binary) >> FLOAT_EXP_BIT_POS_END) ) )
#define GET_FLOAT_EXPB_VALUE(x) 	( GET_FLOAT_EXP_VALUE(x) - FLOAT_EXP_BIAS_VALUE )


#define DOUBLE_EXP_BIT_POS_START	30
#define DOUBLE_EXP_BIT_POS_END		20
#define DOUBLE_EXP_BIT_MASK			0x7FE00000
#define DOUBLE_EXP_BIAS_VALUE		((sint16)1023)
#define GET_DOUBLE_EXP_VALUE(x) 		( (sint16)( ((DOUBLE_EXP_BIT_MASK & (x).binary[1]) >> DOUBLE_EXP_BIT_POS_END) ) )
#define GET_DOUBLE_EXPB_VALUE(x) 	( GET_DOUBLE_EXP_VALUE(x) - DOUBLE_EXP_BIAS_VALUE )


#define FLOAT_EXP_MAX				((sint16)+127)
#define FLOAT_EXP_MIN				((sint16)-126)
#define FLOAT_EXP_MAX_PLUS_1		((sint16)+128)
#define FLOAT_EXP_MIN_MINUS_1		((sint16)-127)


#define DOUBLE_EXP_MAX				((sint16)+1023)
#define DOUBLE_EXP_MIN				((sint16)-1022)
#define DOUBLE_EXP_MAX_PLUS_1		((sint16)+1024)
#define DOUBLE_EXP_MIN_MINUS_1		((sint16)-1023)


#define FLOAT_MANTISSA_POS_START	22
#define FLOAT_MANTISSA_POS_END		0
#define FLOAT_MANTISSA_BIT_MASK		0x007FFFFF
#define GET_FLOAT_MANTISSA_VALUE(x) ( ((FLOAT_MANTISSA_BIT_MASK & (x).binary) >> FLOAT_MANTISSA_POS_END))
#define GET_FLOAT_MANTISSA_BIT_VALUE(ma, bit_pos) ( ( ((ma) & (1U << (bit_pos)) ) != 0U) ? 1U : 0U )

#define DOUBLE_MANTISSA1_POS_START		19
#define DOUBLE_MANTISSA1_POS_END		0
#define DOUBLE_MANTISSA1_BIT_MASK		0x007FFFFF

#define DOUBLE_MANTISSA0_POS_START		31
#define DOUBLE_MANTISSA0_POS_END		0
#define DOUBLE_MANTISSA0_BIT_MASK		0xFFFFFFFF

#define GET_DOUBLE_MANTISSA1_VALUE(x) ( ((DOUBLE_MANTISSA1_BIT_MASK & (x).binary[1]) >> DOUBLE_MANTISSA1_POS_END))
#define GET_DOUBLE_MANTISSA0_VALUE(x) ( ((DOUBLE_MANTISSA0_BIT_MASK & (x).binary[0]) >> DOUBLE_MANTISSA0_POS_END))
#define GET_DOUBLE_MANTISSA_BIT_VALUE(ma, bit_pos) ( ( ((ma) & (1U << (bit_pos)) ) != 0U) ? 1U : 0U )


/*
 * 種類　　　　指数部　　　仮数部
 * ------------------------------
 * ゼロ　　　　０　　　　　　 ０
 * 非正規化数　０　　　　　　 ０以外
 * 正規化数　　1～254　　　	  任意
 * 無限大　　　255　　　　　  ０
 * NaN　　　　 255　　　　　  ０以外
 */
#define FLOAT_IS_ZERO(x)	( (GET_FLOAT_EXP_VALUE(x) == 0)   && (GET_FLOAT_MANTISSA_VALUE(x) == 0  ) )
#define FLOAT_IS_NORMAL(x)	( (GET_FLOAT_EXP_VALUE(x) >= 1)   && (GET_FLOAT_EXP_VALUE(x)      <= 254) )
#define FLOAT_IS_SBNORM(x)	( (GET_FLOAT_EXP_VALUE(x) == 0)   && (GET_FLOAT_MANTISSA_VALUE(x) != 0  ) )
#define FLOAT_IS_INF(x)		( (GET_FLOAT_EXP_VALUE(x) == 255) && (GET_FLOAT_MANTISSA_VALUE(x) == 0  ) )
#define FLOAT_IS_NAN(x)		( (GET_FLOAT_EXP_VALUE(x) == 255) && (GET_FLOAT_MANTISSA_VALUE(x) != 0  ) )
#define FLOAT_IS_PLUS(x)	( GET_FLOAT_SIGN_BIT_VALUE(x) == 0 )
#define FLOAT_IS_MINUS(x)	( GET_FLOAT_SIGN_BIT_VALUE(x) == 1 )


#define DOUBLE_IS_ZERO(x)	( (GET_DOUBLE_EXP_VALUE(x) == 0)   && (GET_DOUBLE_MANTISSA0_VALUE(x) == 0  ) && (GET_DOUBLE_MANTISSA1_VALUE(x) == 0  ) )
#define DOUBLE_IS_NORMAL(x)	( (GET_DOUBLE_EXP_VALUE(x) >= 1)   && (GET_DOUBLE_EXP_VALUE(x)      <= 2046) )
#define DOUBLE_IS_SBNORM(x)	( (GET_DOUBLE_EXP_VALUE(x) == 0)   && ( (GET_DOUBLE_MANTISSA0_VALUE(x) != 0  ) || (GET_DOUBLE_MANTISSA1_VALUE(x) != 0  )) )
#define DOUBLE_IS_INF(x)	( (GET_DOUBLE_EXP_VALUE(x) == 2047) && (GET_DOUBLE_MANTISSA0_VALUE(x) == 0  ) && (GET_DOUBLE_MANTISSA1_VALUE(x) == 0  ) )
#define DOUBLE_IS_NAN(x)	( (GET_DOUBLE_EXP_VALUE(x) == 2047) && ( (GET_DOUBLE_MANTISSA0_VALUE(x) != 0  ) || (GET_DOUBLE_MANTISSA1_VALUE(x) != 0  )) )
#define DOUBLE_IS_PLUS(x)	( GET_DOUBLE_SIGN_BIT_VALUE(x) == 0 )
#define DOUBLE_IS_MINUS(x)	( GET_DOUBLE_SIGN_BIT_VALUE(x) == 1 )


#define FLOAT_SET_SIGN_REVERSE(x)	\
do { \
	if (FLOAT_IS_PLUS(x)) {	\
		FLOAT_SIGN_BIT_SET(x);	\
	}	\
	else {	\
		FLOAT_SIGN_BIT_CLR(x);	\
	}	\
} while (0)

#define DOUBLE_SET_SIGN_REVERSE(x)	\
do { \
	if (DOUBLE_IS_PLUS(x)) {	\
		DOUBLE_SIGN_BIT_SET(x);	\
	}	\
	else {	\
		DOUBLE_SIGN_BIT_CLR(x);	\
	}	\
} while (0)


typedef union {
	float32		data;
	uint32 		binary;
} FloatBinaryDataType;

typedef union {
	float64		data;
	uint32 		binary[2];
} DoubleBinaryDataType;

static inline bool float_is_qnan(FloatBinaryDataType x)
{
	if (!FLOAT_IS_NAN(x)) {
		return FALSE;
	}
	if ((x.binary & (1U << FLOAT_MANTISSA_POS_START)) != 0) {
		return TRUE;
	}
	else {
		return FALSE;
	}
}
static inline bool float_is_snan(FloatBinaryDataType x)
{
	if (!FLOAT_IS_NAN(x)) {
		return FALSE;
	}
	if ((x.binary & (1U << FLOAT_MANTISSA_POS_START)) != 0) {
		return FALSE;
	}
	else {
		return TRUE;
	}
}

static inline void float_get_qnan(FloatBinaryDataType *x)
{
	x->binary = 0x7FFFFFFF;
	return;
}
static inline void float_get_snan(FloatBinaryDataType *x)
{
	x->binary = ( 0x7FFFFFFF & ~(1U << FLOAT_MANTISSA_POS_START) );
	return;
}


static inline bool double_is_qnan(DoubleBinaryDataType x)
{
	if (!DOUBLE_IS_NAN(x)) {
		return FALSE;
	}
	if ((x.binary[1] & (1U << DOUBLE_MANTISSA1_POS_START)) != 0) {
		return TRUE;
	}
	else {
		return FALSE;
	}
}
static inline bool double_is_snan(DoubleBinaryDataType x)
{
	if (!DOUBLE_IS_NAN(x)) {
		return FALSE;
	}
	if ((x.binary[1] & (1U << DOUBLE_MANTISSA1_POS_START)) != 0) {
		return FALSE;
	}
	else {
		return TRUE;
	}
}

static inline void double_get_qnan(DoubleBinaryDataType *x)
{
	x->binary[1] = 0x7FFFFFFF;
	x->binary[0] = 0xFFFFFFFF;
	return;
}
static inline void double_get_snan(DoubleBinaryDataType *x)
{
	x->binary[1] = ( 0x7FFFFFFF & ~(1U << DOUBLE_MANTISSA1_POS_START) );
	x->binary[0] = 0xFFFFFFFF;
	return;
}

#define SYS_FPSR_CC_BIT_START 24
#define SYS_FPCC_CC_BIT_START 0

static inline void sys_set_fpsr_cc(CpuRegisterType *reg, uint8 data)
{
	/*
	 * FPSR
	 */
	uint32 *regp = cpu_get_sysreg2(&reg->sys, SYS_GRP_CPU, SYS_REG_FPSR);
	SYS_SET_DATA8(regp, SYS_FPSR_CC_BIT_START, data);

	/*
	 * FPCC
	 */
	regp = cpu_get_sysreg2(&reg->sys, SYS_GRP_CPU, SYS_REG_FPCC);
	SYS_SET_DATA8(regp, SYS_FPCC_CC_BIT_START, data);
	return;
}
static inline uint8 sys_get_fpsr_cc(CpuRegisterType *reg)
{
	uint32 *regp = cpu_get_sysreg2(&reg->sys, SYS_GRP_CPU, SYS_REG_FPSR);
	return SYS_GET_DATA8(regp, SYS_FPSR_CC_BIT_START);
}
#endif /* _CPU_FPU_OPS_H_ */
