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
#include "cpu.h"
#include "cpuemu_ops.h"
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
#include "athrill_can_frame.h"
#endif
#include "mapping/can_register.h"
#include "mapping/can_register_mapping.h"
#include <stdio.h>

struct CanDeviceState *can_device_state(void)
{
	return virtual_cpu.target_state.device.can;
}

uint64 can_time_ns(uint64 clock)
{
	uint64 mhz = can_device_state()->mhz;
	return (clock / mhz) * 1000U + (clock % mhz) * 1000U / mhz;
}

uint64 can_clock_at(uint64 ns)
{
	uint64 mhz = can_device_state()->mhz;
	if (ns == UINT64_MAX) {
		return UINT64_MAX;
	}
	return (ns / 1000U) * mhz + ((ns % 1000U) * mhz + 999U) / 1000U;
}

void can_line_init(struct CanDeviceState *state)
{
	bool need_legacy = FALSE;
	for (CanChannelIdType cid = 0; cid < CAN_CHANNEL_NUM; cid++) {
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
		char key[32];
		char *name;
		snprintf(key, sizeof(key), "DEVICE_CONFIG_CAN%u_BUS", cid);
		if (cpuemu_get_devcfg_string(key, &name) == STD_E_OK) {
			can_bus_open(state, cid, name);
			continue;
		}
#endif
		state->line[cid].legacy = state->legacy != NULL;
		need_legacy |= state->line[cid].legacy;
	}
	if (need_legacy) {
		state->legacy->init();
	}
	for (CanChannelIdType cid = 0; cid < CAN_CHANNEL_NUM; cid++) {
		CanLine *line = &state->line[cid];
		if (line->legacy) {
			line->legacy = state->legacy_state != NULL && state->legacy->configured(cid);
			state->polling |= line->legacy;
		}
	}
	state->dirty = TRUE;
}

void can_line_close(struct CanDeviceState *state, bool reset)
{
	for (CanChannelIdType cid = 0; cid < CAN_CHANNEL_NUM; cid++) {
		CanLine *line = &state->line[cid];
		if (line->port != NULL) {
			AthrillSimTime now = { can_time_ns(state->clock) };
			if (reset) {
				state->ops->reset(line->port, now);
			}
			else {
				state->ops->close(line->port, now);
			}
		}
		line->tx = (CanTxRequest){0};
		line->bus_state = 0;
		line->end_clock = 0;
	}
	state->active = 0;
}

void can_line_update(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	CanModeChannelType *channel = &state->mode_global.channel[cid];
	uint32 flags = 0;
	if (state->mode_global.mode == GlobalMode_RUN && channel->mode == ChannelMode_COMM &&
			can_test_mode(channel) < 2U) {
		flags = ATHRILL_DEVICE_BUS_CAN_RECEIVE;
		if (can_test_mode(channel) == 0) {
			flags |= ATHRILL_DEVICE_BUS_CAN_ACKNOWLEDGE;
		}
		if (!line->port && !line->legacy && !line->alone) {
			line->alone = TRUE;
			fprintf(stderr, "WARNING: CAN%u is on no bus, nobody acknowledges its frames (DEVICE_CONFIG_CAN%u_BUS)\n", cid, cid);
		}
	}
	if (line->port && flags != line->bus_state) {
		AthrillSimTime now = { can_time_ns(state->clock) };
		state->ops->set_state(line->port, now, flags);
		line->bus_state = flags;
		if (flags) {
			state->active |= 1U << cid;
		}
		else {
			state->active &= ~(1U << cid);
		}
	}
	if (line->tx.pending && (channel->mode == ChannelMode_RESET || channel->mode == ChannelMode_STOP)) {
		can_line_cancel(cid);
		line->tx = (CanTxRequest){0};
	}
}

uint32 can_line_rate(CanChannelIdType cid)
{
	uint32 cfg;
	uint32 global;
	can_register_read_data32(CAN_REG_RSCANnCmCFG(cid), &cfg);
	can_register_read_data32(CAN_REG_RSCANnGCFG, &global);
	/* Assume a 16 MHz CAN crystal and a quarter-rate peripheral clock. */
	uint64 hz = (global & 16U) ? 16000000U : can_device_state()->mhz * 250000ULL;
	uint32 prescaler = (cfg & 0x3ffU) + 1U;
	uint32 quanta = 3U + ((cfg >> 16U) & 15U) + ((cfg >> 20U) & 7U);
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
	return athrill_can_bits_per_second(hz, prescaler, quanta);
#else
	return hz / (prescaler * quanta);
#endif
}

void can_line_start(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	if (can_test_mode(&state->mode_global.channel[cid]) < 2U) {
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
		if (line->port) {
			can_bus_submit(cid);
			return;
		}
#endif
		if (line->legacy) {
			if (state->legacy->tx.start_send(cid, &line->tx.data) != STD_E_OK) {
				line->tx.pending = FALSE;
				return;
			}
			can_tx_event(cid, CAN_STARTED);
			return;
		}
	}
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
	uint64 duration = can_frame_duration(cid);
#else
	/* Without the frame helper, time an isolated classical frame without stuffing. */
	CanDataType *data = &line->tx.data;
	uint32 bits = data->ide ? 67U : 47U;
	if (!data->rtr) {
		bits += 8U * (data->dlc > 8U ? 8U : data->dlc);
	}
	uint32 rate = can_line_rate(cid);
	uint64 duration = rate ? (bits * 1000000000ULL + rate - 1U) / rate : 0U;
#endif
	line->end_clock = can_clock_at(can_time_ns(state->clock) + duration);
	can_tx_event(cid, CAN_STARTED);
}

void can_line_cancel(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	if (line->port && line->tx.pending && !line->end_clock) {
		AthrillSimTime now = { can_time_ns(state->clock) };
		state->ops->cancel(line->port, now, line->request);
	}
	line->end_clock = 0;
}

uint64 can_line_events(CanChannelIdType cid)
{
	struct CanDeviceState *state = can_device_state();
	CanLine *line = &state->line[cid];
	uint64 next = UINT64_MAX;
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
	if (line->port && (line->bus_state || line->tx.pending)) {
		next = can_bus_events(cid);
	}
#endif
	if (line->end_clock && state->clock >= line->end_clock) {
		line->end_clock = 0;
		can_tx_event(cid, can_test_mode(&state->mode_global.channel[cid]) >= 2U ? CAN_SENT : CAN_NO_ACK);
		state->changed = TRUE;
	}
	if (state->dirty || state->changed) {
		can_tx_select(cid);
	}
	if (line->end_clock && line->end_clock < next) {
		next = line->end_clock;
	}
	return next;
}
