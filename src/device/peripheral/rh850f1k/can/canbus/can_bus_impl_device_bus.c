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
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
#include "can_state.h"
#include "can_rx.h"
#include "cpuemu_ops.h"
#include "athrill_machine_thread.h"
#include "athrill_can_frame.h"
#include "mapping/can_register.h"

void can_bus_open(struct CanDeviceState *state, CanChannelIdType cid, const char *name)
{
	AthrillMachineDeviceBus bus = athrill_machine_device_bus(athrill_current_thread_machine());
	if (bus.ops != NULL) {
		state->ops = bus.ops;
		state->line[cid].port = bus.ops->open(bus.bus, bus.machine, name,
				CAN_REG_RSCANnCmCFG(cid), ATHRILL_DEVICE_BUS_CAN);
	}
}

static AthrillDeviceBusFrame frame_of(const CanTxRequest *tx)
{
	const CanDataType *data = &tx->data;
	uint32 length = athrill_can_length(data->dlc, 0);
	AthrillDeviceBusFrame frame = {
		.data = data->data,
		.size = data->rtr ? 0U : length,
		.as.can = {
			.id = data->id & (data->ide ? 0x1fffffffU : 0x7ffU),
			.extended = data->ide,
			.remote = data->rtr,
			.single_shot = tx->one_shot,
			.length = length
		}
	};
	return frame;
}

uint64 can_frame_duration(CanChannelIdType cid)
{
	AthrillDeviceBusFrame frame = frame_of(&can_device_state()->line[cid].tx);
	return athrill_can_frame_ns(&frame, can_line_rate(cid), 0);
}

void can_bus_submit(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	AthrillDeviceBusFrame frame = frame_of(&line->tx);
	AthrillSimTime now = { can_time_ns(state->clock) };
	uint64 duration = athrill_can_frame_ns(&frame, can_line_rate(cid), 0);
	if (duration != 0) {
		line->request = state->ops->submit(line->port, now, now, duration, &frame);
	}
}

static void receive(CanChannelIdType cid, const AthrillDeviceBusFrame *frame)
{
	const AthrillDeviceBusCan *can = &frame->as.can;
	uint32 length = can->remote ? can->length : frame->size;
	if (can->fd || length > 8U || (can->remote && frame->size != 0)) {
		return;
	}
	CanDataType data = {
		.id = can->id,
		.ide = can->extended,
		.rtr = can->remote,
		.dlc = athrill_can_dlc(length)
	};
	if (frame->size) {
		memcpy(data.data, frame->data, frame->size);
	}
	can_rx_deliver(cid, &data);
}

uint64 can_bus_events(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	uint64 next = can_clock_at(state->ops->next_event(line->port).ns);
	if (next > state->clock) {
		return next;
	}
	AthrillSimTime now = { can_time_ns(state->clock) };
	AthrillDeviceBusEvent event;
	while (state->ops->take(line->port, now, &event)) {
		state->changed = TRUE;
		if (event.kind == ATHRILL_DEVICE_BUS_RECEIVED) {
			if (line->bus_state & ATHRILL_DEVICE_BUS_CAN_RECEIVE) {
				receive(cid, &event.frame);
			}
			continue;
		}
		if (!line->tx.pending || event.request != line->request) {
			continue;
		}
		switch (event.kind) {
		case ATHRILL_DEVICE_BUS_STARTED:
			can_tx_event(cid, CAN_STARTED);
			break;
		case ATHRILL_DEVICE_BUS_SENT:
			can_tx_event(cid, CAN_SENT);
			break;
		case ATHRILL_DEVICE_BUS_NOT_ACKNOWLEDGED:
			can_tx_event(cid, CAN_NO_ACK);
			break;
		case ATHRILL_DEVICE_BUS_ARBITRATION_LOST:
			can_tx_event(cid, CAN_LOST);
			break;
		case ATHRILL_DEVICE_BUS_CANCELLED:
			can_tx_event(cid, CAN_CANCELLED);
			break;
		default:
			break;
		}
	}
	return can_clock_at(state->ops->next_event(line->port).ns);
}
#endif
