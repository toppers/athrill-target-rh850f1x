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
#include "can_rx.h"
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
#include "athrill_can_frame.h"
#endif

static uint32 can_tx_priority(const CanDataType *data)
{
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
	AthrillDeviceBusCan frame = {
		.id = data->id,
		.extended = data->ide,
		.remote = data->rtr
	};
	return athrill_can_priority(&frame);
#else
	uint32 base = data->ide ? data->id >> 18U : data->id & 0x7ffU;
	uint32 tail = data->ide ? (3U << 19U) | ((data->id & 0x3ffffU) << 1U) : 0U;
	return (base << 21U) | tail | (data->rtr << (data->ide ? 0U : 20U));
#endif
}

static void consider(CanTxRequest *best, const CanDataType *data, uint8 type,
	CanBufferIdxType index, CanBufferIdxType number)
{
	if (best->pending && !can_mode_global.config.enable_tx_bufno_first) {
		uint32 priority = can_tx_priority(data);
		uint32 previous = can_tx_priority(&best->data);
		if (priority > previous || (priority == previous && number >= best->history.bufno)) {
			return;
		}
	}
	else if (best->pending && number >= best->history.bufno) {
		return;
	}
	best->pending = TRUE;
	best->data = *data;
	best->index = index;
	best->history.buftype = type;
	best->history.bufno = number;
	best->history.label = data->label;
}

static CanTxRequest select_request(CanChannelIdType cid)
{
	CanTxRequest best = {0};
	CanDataType data;
	for (CanBufferIdxType i = 0; i < CAN_TX_CHANNEL_BUFFER_NUM; i++) {
		if (can_txbuffer_peek_txdata(cid, i, &data) == STD_E_OK) {
			consider(&best, &data, CAN_TX_HISTORY_BUFTYPE_BUFFER, i, i);
		}
		if (!can_mode_global.config.enable_tx_bufno_first &&
				can_txque_peek_txdata(cid, i, &data) == STD_E_OK) {
			consider(&best, &data, CAN_TX_HISTORY_BUFTYPE_QUEUE, i, i);
		}
	}
	for (CanBufferIdxType i = 0; i < CAN_TXRX_CHANNEL_FIFO_NUM; i++) {
		if (can_txrxfifo_peek_txdata(cid, i, &data) == STD_E_OK) {
			CanBufferIdxType link = can_txrx_fifo_control.buf[cid][i].config.tx_bufno;
			consider(&best, &data, CAN_TX_HISTORY_BUFTYPE_FIFO, i, link);
		}
	}
	if (best.history.buftype == CAN_TX_HISTORY_BUFTYPE_BUFFER) {
		best.one_shot = can_tx_buffer_control.buf[cid][best.index].ctrl.one_shot;
	}
	return best;
}

static void finish_buffer(CanTxBufferType *buffer, uint8 result)
{
	buffer->status.result = result;
	buffer->status.sending = FALSE;
	buffer->ctrl.req_tx = FALSE;
	buffer->ctrl.abort = FALSE;
	buffer->ctrl.one_shot = FALSE;
}

void can_tx_abort(CanChannelIdType cid, CanBufferIdxType index)
{
	CanTxRequest *tx = &can_device_state()->line[cid].tx;
	CanTxBufferType *buffer = &can_tx_buffer_control.buf[cid][index];
	if (tx->pending && tx->history.buftype == CAN_TX_HISTORY_BUFTYPE_BUFFER && tx->index == index) {
		buffer->ctrl.abort = TRUE;
	}
	else {
		finish_buffer(buffer, CAN_TX_BUFFER_RESULT_ABORT);
	}
}

void can_tx_select(CanChannelIdType cid)
{
	CanLine *line = &can_device_state()->line[cid];
	CanModeChannelType *channel = &can_mode_global.channel[cid];
	if (line->tx.started) {
		return;
	}
	CanTxRequest next = {0};
	if (can_mode_global.mode == GlobalMode_RUN && channel->mode == ChannelMode_COMM &&
			can_test_mode(channel) != 1U) {
		next = select_request(cid);
	}
	if (line->tx.pending) {
		if (next.pending && next.index == line->tx.index &&
				next.history.buftype == line->tx.history.buftype) {
			return;
		}
		can_line_cancel(cid);
		if (line->tx.history.buftype == CAN_TX_HISTORY_BUFTYPE_BUFFER) {
			CanTxBufferType *buffer = &can_tx_buffer_control.buf[cid][line->tx.index];
			if (buffer->ctrl.abort) {
				finish_buffer(buffer, CAN_TX_BUFFER_RESULT_ABORT);
			}
		}
	}
	line->tx = next;
	if (next.pending) {
		can_line_start(cid);
	}
}

static void record_success(CanChannelIdType cid, CanTxRequest *tx)
{
	CanModeChannelType *channel = &can_mode_global.channel[cid];
	if (channel->tec != 0) {
		channel->tec--;
	}
	if (can_test_mode(channel) >= 2U) {
		CanDataType received = tx->data;
		if (received.rtr) {
			memset(received.data, 0, sizeof(received.data));
		}
		can_rx_deliver(cid, &received);
	}
	if (tx->history.buftype == CAN_TX_HISTORY_BUFTYPE_FIFO) {
		can_txrxfifo_notify_txdone(cid, tx->index);
	}
	else if (tx->history.buftype == CAN_TX_HISTORY_BUFTYPE_QUEUE) {
		can_txque_notify_txdone(cid, tx->index);
	}
	else if (!can_tx_history[cid].config.select_tx_buffer) {
		return;
	}
	if (tx->data.history) {
		can_txhl_put_thldata(cid, &tx->history);
	}
}

static void ack_error(CanModeChannelType *channel)
{
	if (!(channel->control & (1U << 23U)) || !(channel->errors & 0x7f00U)) {
		channel->errors |= (1U << 10U) | 1U;
	}
	/* A passive transmitter seeing only missing ACKs stays passive. */
	if (channel->tec < 128U) {
		channel->tec += 8U;
		if (channel->tec == 96U) {
			channel->errors |= 2U;
		}
		if (channel->tec == 128U) {
			channel->errors |= 4U;
		}
	}
}

void can_tx_event(CanChannelIdType cid, CanBusEventKind kind)
{
	CanLine *line = &can_device_state()->line[cid];
	CanTxRequest *tx = &line->tx;
	CanModeChannelType *channel = &can_mode_global.channel[cid];
	CanTxBufferType *buffer = NULL;
	if (tx->history.buftype == CAN_TX_HISTORY_BUFTYPE_BUFFER) {
		buffer = &can_tx_buffer_control.buf[cid][tx->index];
	}
	if (kind == CAN_STARTED) {
		tx->started = TRUE;
		if (buffer != NULL) {
			buffer->status.sending = TRUE;
		}
		can_mode_channel_event(channel, CanModeChannelEvent_COMM_TX_START);
		return;
	}
	if (kind == CAN_LOST) {
		channel->errors |= 1U << 7U;
	}
	if (kind == CAN_NO_ACK) {
		ack_error(channel);
	}
	if (tx->started) {
		can_mode_channel_event(channel, CanModeChannelEvent_COMM_TX_DONE);
	}
	tx->started = FALSE;
	if (buffer != NULL) {
		buffer->status.sending = FALSE;
		if (kind == CAN_SENT) {
			finish_buffer(buffer, buffer->ctrl.abort ? 3U : CAN_TX_BUFFER_RESULT_OK);
		}
		else if (tx->one_shot || buffer->ctrl.abort) {
			finish_buffer(buffer, CAN_TX_BUFFER_RESULT_ABORT);
		}
	}
	if (kind == CAN_SENT) {
		record_success(cid, tx);
	}
	/* DB-43 keeps a losing request unless it was single-shot. */
	if (kind == CAN_LOST && !tx->one_shot) {
		if (buffer == NULL || buffer->ctrl.req_tx) {
			return;
		}
		can_line_cancel(cid);
	}
	tx->pending = FALSE;
}
