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
#include "can_state.h"
#include "can_register_mapping_io.h"
#include "can_register.h"
#include "can_fifo.h"
#include "can_buffer.h"
#include "can_tx_queue.h"
#include "can_tx_history.h"
#include "can_mode_global.h"
#include "can_register_mapping_reset.h"

void can_register_reset_global(CanRegisterResetType type)
{
	if (type == CanRegisterResetType_MCU_RESET) {
		can_mode_global.config.enable_dlc_check = FALSE;
		can_mode_global.config.enable_tx_bufno_first = FALSE;
		can_mode_global.ctrl.enable_fifo_msglost = FALSE;
		can_mode_global.ctrl.enable_dlc_error = FALSE;
		can_mode_global.ctrl.stop = TRUE;
		can_mode_global.ctrl.select_mode = CAN_MODE_GLOBAL_MODE_RESET;
		can_mode_global.mode = GlobalMode_STOP;
		can_mode_global.status.GSLPSTS = TRUE;
		can_mode_global.status.GHLTSTS = FALSE;
		can_mode_global.status.GRSTSTS = TRUE;
	}
	else if (type == CanRegisterResetType_GLOBAL_RESET) {
		can_mode_global.status.dlc_error = FALSE;
		can_device_state()->msg_lost = FALSE;
		can_mode_global.status.GHLTSTS = FALSE;
	}
	else if (type == CanRegisterResetType_CHANNEL_RESET) {
		/* nothing */
	}

	return;
}

void can_register_mapping_io_RSCANnGCFG(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	uint32 data;

	if (io_type == CanRegisterIo_Read) {
		// nothing to do
		// モデル側は参照のみで自発的な更新はしないためモデル情報を取得する必要はない
	}
	else { /* CanRegisterIo_Write */
		//モデルへの同期処理
		can_register_read_data32(CAN_REG_RSCANnGCFG, &data);

		//1 DCE
		CAN_REG_UPDATE_MODEL_FLAG(data, 1U, can_mode_global.config.enable_dlc_check);
		//0 TPRI
		CAN_REG_UPDATE_MODEL_FLAG(data, 0U, can_mode_global.config.enable_tx_bufno_first);
	}
	return;
}
void can_register_mapping_io_RSCANnGCTR(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	uint32 data;
	uint32 current_gslpr;
	uint32 current_gmdc;

	can_register_read_data32(CAN_REG_RSCANnGCTR, &data);
	current_gslpr = CAN_REG_GET_MASK_DATA(data >> 2U, 0x1);
	current_gmdc = CAN_REG_GET_MASK_DATA(data, 0x3);
	if (io_type == CanRegisterIo_Write) {
		//10 THLEIE
		CAN_REG_UPDATE_MODEL_FLAG(data, 10U, can_mode_global.ctrl.enable_tx_history);
		//9 MEIE
		CAN_REG_UPDATE_MODEL_FLAG(data, 9U, can_mode_global.ctrl.enable_fifo_msglost);
		//8 DEIE
		CAN_REG_UPDATE_MODEL_FLAG(data, 8U, can_mode_global.ctrl.enable_dlc_error);

		// 2 GSLPR
		if (current_gslpr != can_mode_global.ctrl.stop) {
			if (current_gslpr != 0U) {
				can_mode_global_event(&can_mode_global, CanModeGlobalEvent_SET_STOP);
			}
			else {
				can_mode_global_event(&can_mode_global, CanModeGlobalEvent_CLR_STOP);
			}
		}
		// 1、 0 GMDC[1:0]
		if (current_gmdc != can_mode_global.ctrl.select_mode) {
			if (current_gmdc == CAN_MODE_GLOBAL_MODE_RUN) {
				can_mode_global_event(&can_mode_global, CanModeGlobalEvent_SET_RUN);
			}
			else if (current_gmdc == CAN_MODE_GLOBAL_MODE_RESET) {
				can_mode_global_event(&can_mode_global, CanModeGlobalEvent_SET_RESET);
			}
			else if (current_gmdc == CAN_MODE_GLOBAL_MODE_WAIT) {
				can_mode_global_event(&can_mode_global, CanModeGlobalEvent_SET_TEST);
			}
		}

	}
	// 2 GSLPR
	CAN_REG_UPDATE_REG_BIT(can_mode_global.ctrl.stop, 2U, data);
	// 1、 0 GMDC[1:0]
	data &= ~0x3;
	data |= can_mode_global.ctrl.select_mode;
	can_register_write_data32(CAN_REG_RSCANnGCTR, data);

	return;
}
void can_register_mapping_io_RSCANnGSTS(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	uint32 data = 0x0;
	if (io_type == CanRegisterIo_Read) {
		// 0 GRSTSTS
		CAN_REG_UPDATE_REG_BIT(can_mode_global.status.GRSTSTS, 0U, data);
		// 1 GHLTSTS
		CAN_REG_UPDATE_REG_BIT(can_mode_global.status.GHLTSTS, 1U, data);
		// 2 GSLPSTS
		CAN_REG_UPDATE_REG_BIT(can_mode_global.status.GSLPSTS, 2U, data);
		// 3 GRAMINIT　固定値(0)とする
		can_register_write_data32(CAN_REG_RSCANnGSTS, data);
	}
	else {
		// nothing to do
	}
	return;
}
void can_register_mapping_io_RSCANnGERFL(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	uint32 i;
	uint32 data;

	can_register_read_data32(CAN_REG_RSCANnGERFL, &data);
	if (io_type == CanRegisterIo_Read) {
		data = 0;
		//0 DEF
		CAN_REG_UPDATE_REG_BIT(can_mode_global.status.dlc_error, 0U, data);

		//1 MES
		CAN_REG_UPDATE_REG_BIT(can_mode_global_is_msglost(), 1U, data);

		for (i = 0; i < CAN_CHANNEL_NUM; i++) {
			if (can_tx_history[i].status.thl_ovr == TRUE) {
				//2 THLES
				data |= (1U << 2U);
				break;
			}
		}

		can_register_write_data32(CAN_REG_RSCANnGERFL, data);
	}
	else { /* CanRegisterIo_Write */
		//モデルへの同期処理

		if ((data & 2U) == 0) {
			can_device_state()->msg_lost = FALSE;
		}
		//0 DEF
		if ((data & 0x1) == 0x0) {
			can_mode_global.status.dlc_error = FALSE;
		}
	}
	return;
}

uint32 can_tx_interrupt_status(CanChannelIdType cid)
{
	uint32 flags = 0;
	for (CanBufferIdxType bid = 0; bid < CAN_TX_CHANNEL_BUFFER_NUM; bid++) {
		uint32 number = CAN_TX_BUFFER_ID(cid, bid);
		uint32 bank = CAN_TX_BUFFER_FLAG_ID(number);
		uint8 result = can_tx_buffer_control.buf[cid][bid].status.result;
		if ((result & CAN_TX_BUFFER_RESULT_OK) &&
				CAN_DATA_IS_BITSET(can_tx_buffer_control.intr_enable[bank], CAN_TX_BUFFER_FLAG_IDX(number))) {
			flags |= 1U;
		}
		if (result == CAN_TX_BUFFER_RESULT_ABORT && (can_mode_global.channel[cid].control & (1U << 16U))) {
			flags |= 2U;
		}
	}
	if (can_tx_queue[cid].config.enable_intr && can_tx_queue[cid].status.intr_req) {
		flags |= 4U;
	}
	for (CanBufferIdxType bid = 0; bid < CAN_TXRX_CHANNEL_FIFO_NUM; bid++) {
		CanTxRxFifoBufferType *fifo = &can_txrx_fifo_control.buf[cid][bid];
		if (fifo->config.enable_tx_intr && fifo->status.tx_intr) {
			flags |= 8U;
		}
	}
	if (can_tx_history[cid].config.enable_intr && can_tx_history[cid].status.thl_intr) {
		flags |= 16U;
	}
	return flags;
}

static void tx_interrupt_register(CanRegisterIoType io_type, uint32 address, CanChannelIdType first)
{
	if (io_type == CanRegisterIo_Read) {
		uint32 data = 0;
		for (CanChannelIdType cid = first; cid < CAN_CHANNEL_NUM && cid < first + 4U; cid++) {
			data |= can_tx_interrupt_status(cid) << (8U * (cid - first));
		}
		can_register_write_data32(address, data);
	}
}

void can_register_mapping_io_RSCANnGTINTSTS0(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	tx_interrupt_register(io_type, CAN_REG_RSCANnGTINTSTS0, 0);
}

void can_register_mapping_io_RSCANnGTINTSTS1(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	tx_interrupt_register(io_type, CAN_REG_RSCANnGTINTSTS1, 4);
}
