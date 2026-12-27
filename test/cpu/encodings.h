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
#ifndef RH850_TEST_ENCODINGS_H
#define RH850_TEST_ENCODINGS_H

enum { R1 = 1, R2 = 2, R3 = 4 };

typedef struct {
    const char *name;
    OpCodeFormatId format;
    uint16 first, second;
    unsigned fields;
    const char *reason;
} Encoding;

/* Fixed fields from op_format.h, with register slots filled by the cases. */
#define OP(id, fmt, lo, hi, slots) \
    [OpCodeId_##id] = { #id, OP_CODE_FORMAT_##fmt, lo, hi, slots }
#define FP(id, sub) OP(id##_F, F, 0x07e0, sub, R1 | R2 | R3)
#define UNARY(id, selector, sub) OP(id##_F, F, 0x07e0 | selector, sub, R2 | R3)

#define MISSING(id, why) [OpCodeId_##id] = { .name = #id, .reason = why }

static const Encoding encodings[OP_EXEC_TABLE_NUM] = {
    OP(NOP_1, 1, 0x0000, 0x0000, 0),
    OP(SYNCP_1, 1, 0x001f, 0x0000, 0),
    OP(SYNCM_1, 1, 0x001e, 0x0000, 0),
    OP(SYNCE_1, 1, 0x001d, 0x0000, 0),
    OP(SYNCI_1, 1, 0x001c, 0x0000, 0),
    OP(MOV_1, 1, 0x0000, 0x0000, R1 | R2),
    OP(NOT_1, 1, 0x0020, 0x0000, R1 | R2),
    OP(SWITCH_1, 1, 0x0040, 0x0000, R1),
    OP(FETRAP_1, 1, 0x0840, 0x0000, 0),
    OP(DIVH_1, 1, 0x0040, 0x0000, R1 | R2),
    OP(JMP_1, 1, 0x0060, 0x0000, R1),
    OP(SLD_BU_4, 4, 0x0060, 0x0000, R2),
    OP(SLD_HU_4, 4, 0x0070, 0x0000, R2),
    OP(SATSUBR_1, 1, 0x0080, 0x0000, R1 | R2),
    OP(ZXB_1, 1, 0x0080, 0x0000, R1),
    OP(SATSUB_1, 1, 0x00a0, 0x0000, R1 | R2),
    OP(SXB_1, 1, 0x00a0, 0x0000, R1),
    OP(SATADD_1, 1, 0x00c0, 0x0000, R1 | R2),
    OP(ZXH_1, 1, 0x00c0, 0x0000, R1),
    OP(MULH_1, 1, 0x00e0, 0x0000, R1 | R2),
    OP(SXH_1, 1, 0x00e0, 0x0000, R1),
    OP(OR_1, 1, 0x0100, 0x0000, R1 | R2),
    OP(XOR_1, 1, 0x0120, 0x0000, R1 | R2),
    OP(AND_1, 1, 0x0140, 0x0000, R1 | R2),
    OP(TST_1, 1, 0x0160, 0x0000, R1 | R2),
    OP(SUBR_1, 1, 0x0180, 0x0000, R1 | R2),
    OP(SUB_1, 1, 0x01a0, 0x0000, R1 | R2),
    OP(ADD_1, 1, 0x01c0, 0x0000, R1 | R2),
    OP(CMP_1, 1, 0x01e0, 0x0000, R1 | R2),
    OP(MOV_2, 2, 0x0200, 0x0000, R2),
    OP(SATADD_2, 2, 0x0220, 0x0000, R2),
    OP(ADD_2, 2, 0x0240, 0x0000, R2),
    OP(CMP_2, 2, 0x0260, 0x0000, R2),
    OP(SHR_2, 2, 0x0280, 0x0000, R2),
    OP(SAR_2, 2, 0x02a0, 0x0000, R2),
    OP(SHL_2, 2, 0x02c0, 0x0000, R2),
    OP(MULH_2, 2, 0x02e0, 0x0000, R2),
    OP(JR_6, 6, 0x02e0, 0x0000, 0),
    OP(JARL_6, 6, 0x02e0, 0x0000, R1),
    OP(SLD_B_4, 4, 0x0300, 0x0000, R2),
    OP(SST_B_4, 4, 0x0380, 0x0000, R2),
    OP(SLD_H_4, 4, 0x0400, 0x0000, R2),
    OP(SST_H_4, 4, 0x0480, 0x0000, R2),
    OP(SLD_W_4, 4, 0x0500, 0x0000, R2),
    OP(SST_W_4, 4, 0x0501, 0x0000, R2),
    OP(Bcond_3, 3, 0x0580, 0x0000, 0),
    OP(ADDI_6, 6, 0x0600, 0x0000, R1 | R2),
    OP(MOVEA_6, 6, 0x0620, 0x0000, R1 | R2),
    OP(MOV_6, 6, 0x0620, 0x0000, R1),
    OP(MOVHI_6, 6, 0x0640, 0x0000, R1 | R2),
    OP(DISPOSE_13, 13, 0x0645, 0x0060, 0),
    OP(SATSUBI_6, 6, 0x0660, 0x0000, R1 | R2),
    OP(ORI_6, 6, 0x0680, 0x0000, R1 | R2),
    OP(XORI_6, 6, 0x06a0, 0x0000, R1 | R2),
    OP(ANDI_6, 6, 0x06c0, 0x0000, R1 | R2),
    OP(MULHI_6, 6, 0x06e0, 0x0000, R1 | R2),
    OP(JMP_6, 6, 0x06e0, 0x0000, R1),
    OP(LOOP_7, 7, 0x06e0, 0x0001, R1),
    OP(LD_B_7, 7, 0x0700, 0x0000, R1 | R2),
    OP(LD_H_7, 7, 0x0720, 0x0000, R1 | R2),
    OP(LD_W_7, 7, 0x0720, 0x0001, R1 | R2),
    OP(ST_B_7, 7, 0x0740, 0x0000, R1 | R2),
    OP(ST_H_7, 7, 0x0760, 0x0000, R1 | R2),
    OP(ST_W_7, 7, 0x0760, 0x0001, R1 | R2),
    OP(LD_B_14, 14, 0x0780, 0x0005, R1 | R3),
    OP(LD_H_14, 14, 0x0780, 0x0007, R1 | R3),
    OP(LD_W_14, 14, 0x0780, 0x0009, R1 | R3),
    OP(ST_B_14, 14, 0x0780, 0x000d, R1 | R3),
    OP(ST_W_14, 14, 0x0780, 0x000f, R1 | R3),
    OP(JR_5, 5, 0x0780, 0x0000, 0),
    OP(JARL_5, 5, 0x0780, 0x0000, R2),
    OP(LD_BU_7, 7, 0x0780, 0x0001, R1 | R2),
    OP(PREPARE_13, 13, 0x0785, 0x0063, 0),
    OP(LD_BU_14, 14, 0x07a0, 0x0005, R1 | R3),
    OP(LD_HU_14, 14, 0x07a0, 0x0007, R1 | R3),
    OP(ST_H_14, 14, 0x07a0, 0x000d, R1 | R3),
    OP(LD_DW_14, 14, 0x07a0, 0x0009, R1 | R3),
    OP(ST_DW_14, 14, 0x07a0, 0x000f, R1 | R3),
    OP(SET1_8, 8, 0x07c0, 0x0000, R1),
    OP(NOT1_8, 8, 0x47c0, 0x0000, R1),
    OP(CLR1_8, 8, 0x87c0, 0x0000, R1),
    OP(TST1_8, 8, 0xc7c0, 0x0000, R1),
    OP(LD_HU_7, 7, 0x07e0, 0x0001, R1 | R2),
    OP(Bcond_7, 7, 0x07e0, 0x0001, 0),
    OP(SETF_9, 9, 0x07e0, 0x0000, R2),
    OP(LDSR_9, 9, 0x2fe4, 0x0020, 0),
    OP(STSR_9, 9, 0x37e5, 0x0040, 0),
    OP(BINS_9, 9, 0x07e0, 0x6090, R1 | R2),
    OP(SHR_9, 9, 0x07e0, 0x0080, R1 | R2),
    OP(SHR_11, 11, 0x07e0, 0x0082, R1 | R2 | R3),
    OP(SAR_9, 9, 0x07e0, 0x00a0, R1 | R2),
    OP(SAR_11, 11, 0x07e0, 0x00a2, R1 | R2 | R3),
    OP(SHL_9, 9, 0x07e0, 0x00c0, R1 | R2),
    OP(SHL_11, 11, 0x07e0, 0x00c2, R1 | R2 | R3),
    OP(ROTL_7, 7, 0x07e0, 0x00c4, R2 | R3),
    OP(SET1_9, 9, 0x07e0, 0x00e0, R1 | R2),
    OP(NOT1_9, 9, 0x07e0, 0x00e2, R1 | R2),
    OP(CLR1_9, 9, 0x07e0, 0x00e4, R1 | R2),
    OP(TST1_9, 9, 0x07e0, 0x00e6, R1 | R2),
    OP(CAXI_11, 11, 0x07e0, 0x00ee, R1 | R2 | R3),
    OP(TRAP_10, 10, 0x07e1, 0x0100, 0),
    OP(HALT_10, 10, 0x07e0, 0x0120, 0),
    OP(RETI_10, 10, 0x07e0, 0x0140, 0),
    OP(EIRET_10, 10, 0x07e0, 0x0148, 0),
    OP(FERET_10, 10, 0x07e0, 0x014a, 0),
    OP(DI_10, 10, 0x07e0, 0x0160, 0),
    OP(PUSHSP_11, 11, 0x47e0, 0x0160, R1 | R3),
    OP(POPSP_11, 11, 0x67e0, 0x0160, R1 | R3),
    OP(EI_10, 10, 0x87e0, 0x0160, 0),
    OP(SYSCALL_10, 10, 0xd7e1, 0x0160, 0),
    OP(JARL_11, 11, 0xc7e0, 0x0160, R1 | R3),
    OP(SASF_9, 9, 0x07e0, 0x0200, R2),
    OP(MUL_11, 11, 0x07e0, 0x0220, R1 | R2 | R3),
    OP(MULU_11, 11, 0x07e0, 0x0222, R1 | R2 | R3),
    OP(MUL_12, 12, 0x07e0, 0x0244, R2 | R3),
    OP(MULU_12, 12, 0x07e0, 0x0246, R2 | R3),
    OP(DIVH_11, 11, 0x07e0, 0x0280, R1 | R2 | R3),
    OP(DIVHU_11, 11, 0x07e0, 0x0282, R1 | R2 | R3),
    OP(DIV_11, 11, 0x07e0, 0x02c0, R1 | R2 | R3),
    OP(DIVU_11, 11, 0x07e0, 0x02c2, R1 | R2 | R3),
    OP(DIVQ_11, 11, 0x07e0, 0x02e0, R1 | R2 | R3),
    OP(DIVQU_11, 11, 0x07e0, 0x02e2, R1 | R2 | R3),
    OP(CMOV_12, 12, 0x07e0, 0x0300, R2 | R3),
    OP(CMOV_11, 11, 0x07e0, 0x0320, R1 | R2 | R3),
    OP(BSW_12, 12, 0x07e0, 0x0340, R2 | R3),
    OP(BSH_12, 12, 0x07e0, 0x0342, R2 | R3),
    OP(HSW_12, 12, 0x07e0, 0x0344, R2 | R3),
    OP(HSH_12, 12, 0x07e0, 0x0346, R2 | R3),
    OP(LDL_W_7, 7, 0x07e0, 0x0378, R1 | R3),
    OP(SCH0R_9, 9, 0x07e0, 0x0360, R2 | R3),
    OP(SCH1R_9, 9, 0x07e0, 0x0362, R2 | R3),
    OP(STC_W_7, 7, 0x07e0, 0x037a, R1 | R3),
    OP(SCH0L_9, 9, 0x07e0, 0x0364, R2 | R3),
    OP(SCH1L_9, 9, 0x07e0, 0x0366, R2 | R3),
    OP(SATSUB_11, 11, 0x07e0, 0x039a, R1 | R2 | R3),
    OP(SBF_11, 11, 0x07e0, 0x0380, R1 | R2 | R3),
    OP(SATADD_11, 11, 0x07e0, 0x03ba, R1 | R2 | R3),
    OP(ADF_11, 11, 0x07e0, 0x03a0, R1 | R2 | R3),
    OP(MAC_11, 11, 0x07e0, 0x03ca, R1 | R2 | R3),
    OP(MACU_11, 11, 0x07e0, 0x03ea, R1 | R2 | R3),
    FP(CMOVF_S, 0x402),
    FP(CMOVF_D, 0x412),
    OP(TRFSR_F, F, 0x07e0, 0x0402, 0),
    FP(CMPF_S, 0x422),
    FP(CMPF_D, 0x432),
    UNARY(ABSF_S,  0, 0x448),
    UNARY(ABSF_D,  0, 0x458),
    UNARY(CEILF_DL,  2, 0x454),
    UNARY(CEILF_DUL, 18, 0x454),
    UNARY(CEILF_DUW, 18, 0x450),
    UNARY(CEILF_DW,  2, 0x450),
    UNARY(CVTF_LS,  1, 0x442),
    UNARY(CVTF_SUW, 20, 0x440),
    UNARY(CVTF_SW,  4, 0x440),
    UNARY(CVTF_ULS, 17, 0x442),
    UNARY(CVTF_UWS, 16, 0x442),
    UNARY(CVTF_WS,  0, 0x442),
    UNARY(CVTF_LD,  1, 0x452),
    UNARY(CVTF_DL,  4, 0x454),
    UNARY(CVTF_DUL, 20, 0x454),
    UNARY(CVTF_DUW, 20, 0x450),
    UNARY(CVTF_DW,  4, 0x450),
    UNARY(CVTF_ULD, 17, 0x452),
    UNARY(CVTF_UWD, 16, 0x452),
    UNARY(CVTF_WD,  0, 0x452),
    UNARY(FLOORF_SUL, 19, 0x444),
    UNARY(FLOORF_DL,  3, 0x454),
    UNARY(FLOORF_DUL, 19, 0x454),
    UNARY(FLOORF_DUW, 19, 0x450),
    UNARY(FLOORF_DW,  3, 0x450),
    UNARY(NEGF_S,  1, 0x448),
    UNARY(NEGF_D,  1, 0x458),
    UNARY(RECIPF_D,  1, 0x45e),
    UNARY(RSQRTF_D,  2, 0x45e),
    UNARY(SQRTF_D,  0, 0x45e),
    UNARY(CVTF_DS,  3, 0x452),
    UNARY(CVTF_SD,  2, 0x452),
    UNARY(TRNCF_SUL, 17, 0x444),
    UNARY(TRNCF_SUW, 17, 0x440),
    UNARY(TRNCF_SW,  1, 0x440),
    UNARY(TRNCF_DL,  1, 0x454),
    UNARY(TRNCF_DUL, 17, 0x454),
    UNARY(TRNCF_DUW, 17, 0x450),
    UNARY(TRNCF_DW,  1, 0x450),
    FP(ADDF_S, 0x460),
    FP(ADDF_D, 0x470),
    FP(DIVF_S, 0x46e),
    FP(DIVF_D, 0x47e),
    FP(MAXF_S, 0x468),
    FP(MAXF_D, 0x478),
    FP(MINF_S, 0x46a),
    FP(MINF_D, 0x47a),
    FP(MULF_S, 0x464),
    FP(SUBF_S, 0x462),
    FP(SUBF_D, 0x472),
    FP(MULF_D, 0x474),
    FP(FMAF_S, 0x4e0),
    FP(FMSF_S, 0x4e2),
    FP(FNMAF_S, 0x4e4),
    FP(FNMSF_S, 0x4e6),
    FP(MADDF_S, 0x50a),
    FP(MSUBF_S, 0x52a),
    FP(NMADDF_S, 0x54a),
    FP(NMSUBF_S, 0x56a),

    OP(CALLT_2, 2, 0x0200, 0x0000, 0),
    OP(CTRET_10, 10, 0x07e0, 0x0144, 0),
    OP(CLL_10, 10, 0xffff, 0xf160, 0),
    OP(CACHE_10, 10, 0xe7e0, 0x0160, R1),
    OP(PREF_10, 10, 0xdfe0, 0x0160, R1),
    MISSING(DBTRAP_1, "not supported"),
    OP(RIE_1, 1, 0x0040, 0x0000, 0),
    OP(RIE_10, 10, 0x0ff2, 0x0000, 0),
    OP(SNOOZE_10, 10, 0x0fe0, 0x0120, 0),
    UNARY(CEILF_SL,  2, 0x444),
    UNARY(CEILF_SUL, 18, 0x444),
    UNARY(CEILF_SUW, 18, 0x440),
    UNARY(CEILF_SW,  2, 0x440),
    UNARY(CVTF_HS,  2, 0x442),
    UNARY(CVTF_SH,  3, 0x442),
    UNARY(CVTF_SL,  4, 0x444),
    UNARY(CVTF_SUL, 20, 0x444),
    UNARY(FLOORF_SL,  3, 0x444),
    UNARY(FLOORF_SUW, 19, 0x440),
    UNARY(FLOORF_SW,  3, 0x440),
    UNARY(RECIPF_S,  1, 0x44e),
    UNARY(ROUNDF_SL,  0, 0x444),
    UNARY(ROUNDF_SUL, 16, 0x444),
    UNARY(ROUNDF_SUW, 16, 0x440),
    UNARY(ROUNDF_SW,  0, 0x440),
    UNARY(RSQRTF_S,  2, 0x44e),
    UNARY(SQRTF_S,  0, 0x44e),
    UNARY(TRNCF_SL,  1, 0x444),
};

#undef MISSING
#undef OP
#undef FP
#undef UNARY
#endif
