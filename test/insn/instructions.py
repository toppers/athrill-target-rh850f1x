#  *  TOPPERS athrill
#  *     Athrill is a CPU emulator. Athrill was developed to easily
#  *     execute and debug embedded programs on virtual microcomputer.
#  *
#  *  Copyright (C) 2019 by Center for Embedded Computing Systems
#  *                          Graduate School of Informatics, Nagoya Univ., JAPAN
#  *  Copyright (C) 2019 by ESM, Inc.
#  *
#  *
#  *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
#  *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
#  *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
#  *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
#  *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
#  *      スコード中に含まれていること．
#  *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
#  *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
#  *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
#  *      の無保証規定を掲載すること．
#  *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
#  *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
#  *      と．
#  *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
#  *        作権表示，この利用条件および下記の無保証規定を掲載すること．
#  *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
#  *        報告すること．
#  *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
#  *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
#  *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
#  *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
#  *      免責すること．
#  *
#  *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
#  *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
#  *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
#  *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
#  *  の責任を負わない．
#  *

from pathlib import Path
import re

ROOT = Path(__file__).resolve().parent
# The original cases use this number for a rejected encoding.
NO_OPCODE = 229
# Identifier, manual page, interpreter support, test group, encoding source.
# A missing page marks an extra interpreter ID. A missing ID marks a manual-only form.
FORMS = {
	"ABSF_D_F": (0, "executed", "reserved", "as"),
	"ABSF_S_F": (299, "executed", "floating", "as"),
	"ADD_1": (149, "executed", "integer", "as"),
	"ADD_2": (149, "executed", "integer", "as"),
	"ADDF_D_F": (0, "executed", "reserved", "as"),
	"ADDF_S_F": (300, "executed", "floating", "as"),
	"ADDI_6": (150, "executed", "integer", "as"),
	"ADF_11": (151, "executed", "integer", "as"),
	"AND_1": (152, "executed", "integer", "as"),
	"ANDI_6": (153, "executed", "integer", "as"),
	"BINS_9": (156, "executed", "shifts", "as"),
	"BSH_12": (157, "executed", "shifts", "as"),
	"BSW_12": (158, "executed", "shifts", "as"),
	"Bcond_3": (154, "executed", "branches", "as"),
	"Bcond_7": (154, "executed", "branches", "as"),
	"CALLT_2": (159, "executed", "special", "as"),
	"CAXI_11": (160, "executed", "exceptions", "as"),
	"CEILF_DL_F": (0, "executed", "reserved", "as"),
	"CEILF_DUL_F": (0, "executed", "reserved", "as"),
	"CEILF_DUW_F": (0, "executed", "reserved", "as"),
	"CEILF_DW_F": (0, "executed", "reserved", "as"),
	"CEILF_SL_F": (301, "executed", "floating", "as"),
	"CEILF_SUL_F": (302, "executed", "floating", "as"),
	"CEILF_SUW_F": (303, "executed", "floating", "as"),
	"CEILF_SW_F": (304, "executed", "floating", "as"),
	"CLR1_8": (163, "executed", "memory", "as"),
	"CLR1_9": (163, "executed", "memory", "as"),
	"CMOV_12": (165, "executed", "integer", "as"),
	"CMOV_11": (165, "executed", "integer", "as"),
	"CMOVF_D_F": (0, "executed", "reserved", "as"),
	"CMOVF_S_F": (305, "executed", "floating", "as"),
	"CMP_1": (167, "executed", "integer", "as"),
	"CMP_2": (167, "executed", "integer", "as"),
	"CMPF_D_F": (0, "executed", "reserved", "as"),
	"CMPF_S_F": (306, "executed", "floating", "as"),
	"CTRET_10": (168, "executed", "special", "as"),
	"CVTF_DL_F": (0, "executed", "reserved", "as"),
	"CVTF_DS_F": (0, "executed", "reserved", "as"),
	"CVTF_DUL_F": (0, "executed", "reserved", "as"),
	"CVTF_DUW_F": (0, "executed", "reserved", "as"),
	"CVTF_DW_F": (0, "executed", "reserved", "as"),
	"CVTF_HS_F": (309, "executed", "floating", "as"),
	"CVTF_LD_F": (0, "executed", "reserved", "as"),
	"CVTF_LS_F": (310, "executed", "floating", "as"),
	"CVTF_SD_F": (0, "executed", "reserved", "as"),
	"CVTF_SH_F": (312, "executed", "floating", "as"),
	"CVTF_SL_F": (311, "executed", "floating", "as"),
	"CVTF_SUL_F": (313, "executed", "floating", "as"),
	"CVTF_SUW_F": (314, "executed", "floating", "as"),
	"CVTF_SW_F": (315, "executed", "floating", "as"),
	"CVTF_ULD_F": (0, "executed", "reserved", "as"),
	"CVTF_ULS_F": (316, "executed", "floating", "as"),
	"CVTF_UWD_F": (0, "executed", "reserved", "as"),
	"CVTF_UWS_F": (317, "executed", "floating", "as"),
	"CVTF_WD_F": (0, "executed", "reserved", "as"),
	"CVTF_WS_F": (318, "executed", "floating", "as"),
	"DBTRAP_1": (0, "refused", "reserved", "as"),
	"DI_10": (169, "executed", "exceptions", "as"),
	"DISPOSE_13": (170, "executed", "special", "as"),
	"DIV_11": (172, "executed", "multiply", "as"),
	"DIVF_D_F": (0, "executed", "reserved", "as"),
	"DIVF_S_F": (319, "executed", "floating", "as"),
	"DIVH_1": (173, "executed", "multiply", "as"),
	"DIVH_11": (173, "executed", "multiply", "as"),
	"DIVHU_11": (175, "executed", "multiply", "as"),
	"DIVQ_11": (176, "executed", "multiply", "as"),
	"DIVQU_11": (178, "executed", "multiply", "as"),
	"DIVU_11": (180, "executed", "multiply", "as"),
	"EI_10": (181, "executed", "exceptions", "as"),
	"EIRET_10": (182, "executed", "exceptions", "as"),
	"FERET_10": (183, "executed", "exceptions", "as"),
	"FETRAP_1": (184, "executed", "exceptions", "as"),
	"FLOORF_DL_F": (0, "executed", "reserved", "as"),
	"FLOORF_DUL_F": (0, "executed", "reserved", "as"),
	"FLOORF_DUW_F": (0, "executed", "reserved", "as"),
	"FLOORF_DW_F": (0, "executed", "reserved", "as"),
	"FLOORF_SL_F": (321, "executed", "floating", "as"),
	"FLOORF_SUL_F": (322, "executed", "floating", "as"),
	"FLOORF_SUW_F": (323, "executed", "floating", "as"),
	"FLOORF_SW_F": (324, "executed", "floating", "as"),
	"FMAF_S_F": (325, "executed", "floating", "as"),
	"FMSF_S_F": (327, "executed", "floating", "as"),
	"FNMAF_S_F": (329, "executed", "floating", "as"),
	"FNMSF_S_F": (331, "executed", "floating", "as"),
	"HALT_10": (186, "executed", "exceptions", "as"),
	"HSH_12": (187, "executed", "shifts", "as"),
	"HSW_12": (188, "executed", "shifts", "as"),
	"JARL_6": (189, "executed", "branches", "manual"),
	"JARL_5": (189, "executed", "branches", "as"),
	"JARL_11": (189, "executed", "branches", "as"),
	"JMP_1": (191, "executed", "branches", "as"),
	"JMP_6": (191, "executed", "branches", "as"),
	"JR_6": (192, "executed", "branches", "manual"),
	"JR_5": (192, "executed", "branches", "as"),
	"LDL_W_7": (203, "executed", "memory", "as"),
	"LDSR_9": (204, "executed", "exceptions", "as"),
	"LD_B_7": (193, "executed", "memory", "as"),
	"LD_B_14": (193, "executed", "memory", "as"),
	"LD_BU_7": (194, "executed", "memory", "as"),
	"LD_BU_14": (194, "executed", "memory", "as"),
	"LD_DW_14": (196, "executed", "exceptions", "as"),
	"LD_H_7": (197, "executed", "exceptions", "as"),
	"LD_H_14": (197, "executed", "memory", "as"),
	"LD_HU_14": (199, "executed", "memory", "as"),
	"LD_HU_7": (199, "executed", "memory", "as"),
	"LD_W_7": (201, "executed", "exceptions", "as"),
	"LD_W_14": (201, "executed", "memory", "as"),
	"LOOP_7": (205, "executed", "branches", "as"),
	"MAC_11": (206, "executed", "multiply", "as"),
	"MACU_11": (207, "executed", "multiply", "as"),
	"MADDF_S_F": (0, "executed", "reserved", "manual"),
	"MAXF_D_F": (0, "executed", "reserved", "as"),
	"MAXF_S_F": (333, "executed", "floating", "as"),
	"MINF_D_F": (0, "executed", "reserved", "as"),
	"MINF_S_F": (334, "executed", "floating", "as"),
	"MOV_1": (208, "executed", "integer", "as"),
	"MOV_2": (208, "executed", "integer", "as"),
	"MOV_6": (208, "executed", "integer", "as"),
	"MOVEA_6": (210, "executed", "integer", "as"),
	"MOVHI_6": (211, "executed", "integer", "as"),
	"MSUBF_S_F": (0, "executed", "reserved", "manual"),
	"MUL_11": (212, "executed", "multiply", "as"),
	"MUL_12": (212, "executed", "multiply", "as"),
	"MULF_D_F": (0, "executed", "reserved", "as"),
	"MULF_S_F": (335, "executed", "floating", "as"),
	"MULH_1": (213, "executed", "multiply", "as"),
	"MULH_2": (213, "executed", "multiply", "as"),
	"MULHI_6": (214, "executed", "multiply", "as"),
	"MULU_11": (215, "executed", "multiply", "as"),
	"MULU_12": (215, "executed", "multiply", "as"),
	"NEGF_D_F": (0, "executed", "reserved", "as"),
	"NEGF_S_F": (336, "executed", "floating", "as"),
	"NMADDF_S_F": (0, "executed", "reserved", "manual"),
	"NMSUBF_S_F": (0, "executed", "reserved", "manual"),
	"NOP_1": (216, "executed", "special", "as"),
	"NOT_1": (217, "executed", "integer", "as"),
	"NOT1_8": (218, "executed", "memory", "as"),
	"NOT1_9": (218, "executed", "memory", "as"),
	"OR_1": (220, "executed", "integer", "as"),
	"ORI_6": (221, "executed", "integer", "as"),
	"POPSP_11": (222, "executed", "special", "as"),
	"PREPARE_13": (224, "executed", "special", "as"),
	"PUSHSP_11": (226, "executed", "special", "as"),
	"RECIPF_D_F": (0, "executed", "reserved", "as"),
	"RECIPF_S_F": (337, "executed", "floating", "as"),
	"RETI_10": (0, "executed", "reserved", "as"),
	"RIE_1": (228, "executed", "exceptions", "as"),
	"RIE_10": (228, "executed", "exceptions", "as"),
	"ROTL_7": (229, "executed", "shifts", "as"),
	"ROUNDF_SL_F": (338, "executed", "floating", "manual"),
	"ROUNDF_SUL_F": (339, "executed", "floating", "manual"),
	"ROUNDF_SUW_F": (340, "executed", "floating", "manual"),
	"ROUNDF_SW_F": (341, "executed", "floating", "manual"),
	"RSQRTF_D_F": (0, "executed", "reserved", "as"),
	"RSQRTF_S_F": (342, "executed", "floating", "as"),
	"SAR_2": (230, "executed", "shifts", "as"),
	"SAR_9": (230, "executed", "shifts", "as"),
	"SAR_11": (230, "executed", "shifts", "as"),
	"SASF_9": (232, "executed", "integer", "as"),
	"SATADD_1": (233, "executed", "saturation", "as"),
	"SATADD_2": (233, "executed", "saturation", "as"),
	"SATADD_11": (233, "executed", "saturation", "as"),
	"SATSUB_1": (235, "executed", "saturation", "as"),
	"SATSUB_11": (235, "executed", "saturation", "as"),
	"SATSUBI_6": (237, "executed", "saturation", "as"),
	"SATSUBR_1": (238, "executed", "saturation", "as"),
	"SBF_11": (239, "executed", "integer", "as"),
	"SCH0L_9": (240, "executed", "shifts", "as"),
	"SCH0R_9": (241, "executed", "shifts", "as"),
	"SCH1L_9": (242, "executed", "shifts", "as"),
	"SCH1R_9": (243, "executed", "shifts", "as"),
	"SET1_8": (244, "executed", "memory", "as"),
	"SET1_9": (244, "executed", "memory", "as"),
	"SETF_9": (246, "executed", "integer", "as"),
	"SHL_2": (248, "executed", "shifts", "as"),
	"SHL_9": (248, "executed", "shifts", "as"),
	"SHL_11": (248, "executed", "shifts", "as"),
	"SHR_2": (250, "executed", "shifts", "as"),
	"SHR_9": (250, "executed", "shifts", "as"),
	"SHR_11": (250, "executed", "shifts", "as"),
	"SLD_B_4": (252, "executed", "memory", "as"),
	"SLD_BU_4": (253, "executed", "memory", "as"),
	"SLD_H_4": (254, "executed", "memory", "as"),
	"SLD_HU_4": (255, "executed", "memory", "as"),
	"SLD_W_4": (256, "executed", "memory", "as"),
	"SNOOZE_10": (257, "executed", "special", "as"),
	"SQRTF_D_F": (0, "executed", "reserved", "as"),
	"SQRTF_S_F": (343, "executed", "floating", "as"),
	"SST_B_4": (259, "executed", "memory", "as"),
	"SST_H_4": (260, "executed", "memory", "as"),
	"SST_W_4": (261, "executed", "memory", "as"),
	"STC_W_7": (266, "executed", "memory", "as"),
	"STSR_9": (268, "executed", "exceptions", "as"),
	"ST_B_7": (262, "executed", "memory", "as"),
	"ST_B_14": (262, "executed", "memory", "as"),
	"ST_DW_14": (263, "executed", "exceptions", "as"),
	"ST_H_7": (264, "executed", "exceptions", "as"),
	"ST_H_14": (264, "executed", "memory", "as"),
	"ST_W_7": (265, "executed", "exceptions", "as"),
	"ST_W_14": (265, "executed", "memory", "as"),
	"SUB_1": (269, "executed", "integer", "as"),
	"SUBF_D_F": (0, "executed", "reserved", "as"),
	"SUBF_S_F": (344, "executed", "floating", "as"),
	"SUBR_1": (270, "executed", "integer", "as"),
	"SWITCH_1": (271, "executed", "branches", "as"),
	"SXB_1": (272, "executed", "integer", "as"),
	"SXH_1": (273, "executed", "integer", "as"),
	"SYNCE_1": (274, "executed", "special", "as"),
	"SYNCI_1": (275, "executed", "special", "as"),
	"SYNCM_1": (276, "executed", "special", "as"),
	"SYNCP_1": (277, "executed", "special", "as"),
	"SYSCALL_10": (278, "executed", "exceptions", "as"),
	"TRAP_10": (280, "executed", "exceptions", "as"),
	"TRFSR_F": (345, "executed", "floating", "as"),
	"TRNCF_DL_F": (0, "executed", "reserved", "as"),
	"TRNCF_DUL_F": (0, "executed", "reserved", "as"),
	"TRNCF_DUW_F": (0, "executed", "reserved", "as"),
	"TRNCF_DW_F": (0, "executed", "reserved", "as"),
	"TRNCF_SL_F": (346, "executed", "floating", "as"),
	"TRNCF_SUL_F": (347, "executed", "floating", "as"),
	"TRNCF_SUW_F": (348, "executed", "floating", "as"),
	"TRNCF_SW_F": (349, "executed", "floating", "as"),
	"TST_1": (282, "executed", "integer", "as"),
	"TST1_8": (283, "executed", "memory", "as"),
	"TST1_9": (283, "executed", "memory", "as"),
	"XOR_1": (285, "executed", "integer", "as"),
	"XORI_6": (286, "executed", "integer", "as"),
	"ZXB_1": (287, "executed", "integer", "as"),
	"ZXH_1": (288, "executed", "integer", "as"),
	"CLL_10": (162, "executed", "special", "manual"),
	"CACHE_10": (290, "executed", "special", "as"),
	"PREF_10": (291, "executed", "special", "as"),
}



def records(name):
	for line in (ROOT / name).read_text().splitlines():
		if line and not line.startswith("#"):
			yield line


def check():
	ids = re.findall(r"OpCodeId_(\w+)", (ROOT.parents[1] / "src/cpu/cpu_dec/op_codeid.h").read_text())
	if ids != [key for key, row in FORMS.items() if row[1] != "absent"] + ["Num"]:
		raise ValueError("instruction IDs differ from the target")
	tested = set()
	for line in records("cases.txt"):
		name, number, *_ = line.split()
		if name == "reserved" and int(number) == NO_OPCODE:
			continue
		if name in FORMS and FORMS[name][1] == "absent" and int(number) == NO_OPCODE:
			tested.add(name)
			continue
		if ids[int(number)] != name:
			raise ValueError(line)
		tested.add(name)
	for line in records("known.txt"):
		_, name, field, _, actual = line.split()
		if name == "reserved" and field == "id0":
			decoded = ids[int(actual, 16)]
			if not FORMS[decoded][0]:
				tested.add(decoded)
	source = (ROOT.parents[1] / "src/cpu/cpu_exec/op_exec.h").read_text()
	refused = {key.upper() for key in re.findall(r"#define op_exec_(\w+)\s+NULL", source)}
	if refused != {name.upper() for name, row in FORMS.items() if row[1] == "refused"}:
		raise ValueError("refused handlers differ from the target")
	for name, (page, support, group, source) in FORMS.items():
		if support not in ("executed", "refused", "absent") or source not in ("as", "manual"):
			raise ValueError(name)
		if not group or name not in tested:
			raise ValueError(name)


if __name__ == "__main__":
	check()
