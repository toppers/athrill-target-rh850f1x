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
#include "can_buffer.h"
#include "can_register_mapping_reset.h"

void can_register_reset_tx_buffer_status(CanRegisterResetType type)
{
	if (type == CanRegisterResetType_MCU_RESET) {
		// nothing
	}
	else if (type == CanRegisterResetType_GLOBAL_RESET) {
		// nothing
	}
	else if (type == CanRegisterResetType_CHANNEL_RESET) {
		// nothing
	}

}
void can_register_mapping_io_tx_status(CanRegisterIoType io_type, CanRegisterIoArgType *arg)
{
	if (io_type != CanRegisterIo_Read) {
		return;
	}
	uint32 address = CAN_REG_GET_ALIGNED_ADDR(arg->address);
	uint32 group = (address - CAN_REG_RSCANnTMTRSTSy(0)) / 16U;
	uint32 index = (address - CAN_REG_RSCANnTMTRSTSy(0)) % 16U / 4U;
	uint32 data = 0;
	for (uint32 bit = 0; bit < 32U; bit++) {
		uint32 number = index * 32U + bit;
		CanTxBufferType *buffer = &can_tx_buffer_control.buf[number / 16U][number % 16U];
		bool flag = FALSE;
		switch (group) {
		case 0:
			flag = buffer->ctrl.req_tx;
			break;
		case 1:
			flag = buffer->ctrl.abort;
			break;
		case 2:
			flag = (buffer->status.result & CAN_TX_BUFFER_RESULT_OK) != 0;
			break;
		case 3:
			flag = buffer->status.result == CAN_TX_BUFFER_RESULT_ABORT;
			break;
		}
		CAN_REG_UPDATE_REG_BIT(flag, bit, data);
	}
	can_register_write_data32(address, data);
}
