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
#include "can.h"
#include "cpu.h"
#include <stdlib.h>
#include <stddef.h>
#include "device.h"
#include "std_errno.h"
#include "mpu_types.h"
#include "cpuemu_ops.h"
#include "mpu_ops.h"
#include "assert.h"
#include "mapping/can_register_mapping_reset.h"
#include "mapping/can_register_mapping_io.h"
#include "canbus/can_bus.h"
#include "can_rx.h"
#include "can_tx.h"
#include "can_interrupt.h"
#include <stdio.h>

static Std_ReturnType can_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data);
static Std_ReturnType can_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data);
static Std_ReturnType can_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data);
static Std_ReturnType can_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data);
static Std_ReturnType can_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data);
static Std_ReturnType can_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data);
static Std_ReturnType can_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data);

MpuAddressRegionOperationType	can_memory_operation = {
		.get_data8 		= 	can_get_data8,
		.get_data16		=	can_get_data16,
		.get_data32		=	can_get_data32,

		.put_data8 		= 	can_put_data8,
		.put_data16		=	can_put_data16,
		.put_data32		=	can_put_data32,

		.get_pointer	= can_get_pointer,
};

static void can_reset(void)
{
	CanChannelIdType cid;

	can_register_reset_global(CanRegisterResetType_MCU_RESET);
	for (cid = 0; cid < CAN_CHANNEL_NUM; cid++) {
		can_register_reset_channel(CanRegisterResetType_MCU_RESET, cid);
	}
	can_register_reset_fifo_status(CanRegisterResetType_MCU_RESET);
	can_register_reset_rx_rule(CanRegisterResetType_MCU_RESET);
	can_register_reset_rx_buffer(CanRegisterResetType_MCU_RESET);
	can_register_reset_rx_fifo(CanRegisterResetType_MCU_RESET);
	can_register_reset_tx_buffer(CanRegisterResetType_MCU_RESET);
	can_register_reset_tx_buffer_status(CanRegisterResetType_MCU_RESET);
	can_register_reset_txrx_fifo(CanRegisterResetType_MCU_RESET);

	can_register_reset_tx_queue(CanRegisterResetType_MCU_RESET);
	can_register_reset_tx_history(CanRegisterResetType_MCU_RESET);
}
static const CanBusOperationType *legacy_transport(void)
{
#ifdef RH850_ENABLE_HAKO_CAN
	char *asset_name;
	if (cpuemu_get_devcfg_string("DEBUG_FUNC_HAKO_ASSET_NAME", &asset_name) == STD_E_OK) {
		return &can_bus_operation_impl_hako;
	}
#endif
#ifdef RH850_ENABLE_MROS_CAN
	return &can_bus_operation_impl_ros;
#else
	return NULL;
#endif
}

void device_init_can(MpuAddressRegionType *region)
{
	device_destroy_can();
	struct CanDeviceState *state = calloc(1, sizeof(*state));
	if (state == NULL) {
		fprintf(stderr, "ERROR: CAN allocation failed\n");
		virtual_cpu.target_state.device.failed = TRUE;
		return;
	}
	virtual_cpu.target_state.device.can = state;
	state->region = region;
	state->mhz = cpuemu_get_cpu_frequency();
	state->poll_period = 50000;
	(void)cpuemu_get_devcfg_value("DEVICE_CONFIG_CAN_FD", &state->poll_period);
	if (!state->poll_period) {
		state->poll_period = 1;
	}
	state->legacy = legacy_transport();
	memset(region->data, 0, region->size);
	can_reset();
	/* Without DEBUG_FUNC_ENABLE_CAN the registers answer and nothing is sent. */
	if (virtual_cpu.target_state.device.enable_can) {
		can_line_init(state);
		if (state->polling) {
			/* Active mROS and Hakoniwa transports run alongside the CPU. */
			virtual_cpu.target_state.device.tick_every_clock = TRUE;
		}
	}
}

void device_reset_can(void)
{
	struct CanDeviceState *state = can_device_state();
	if (state == NULL) {
		return;
	}
	can_line_close(state, TRUE);
	memset(state->region->data, 0, state->region->size);
	memset(&state->mode_global, 0, sizeof(*state) - offsetof(struct CanDeviceState, mode_global));
	state->msg_lost = FALSE;
	state->next_poll = 0;
	state->dirty = TRUE;
	can_reset();
}

void device_destroy_can(void)
{
	struct CanDeviceState *state = can_device_state();
	if (state == NULL) {
		return;
	}
	can_line_close(state, FALSE);
	if (state->legacy_state != NULL) {
		state->legacy->destroy();
	}
	free(state);
	virtual_cpu.target_state.device.can = NULL;
}

static void poll_legacy(struct CanDeviceState *state, CanChannelIdType cid)
{
	CanDataType data = {0};
	CanLine *line = &state->line[cid];
	if (can_mode_global.mode != GlobalMode_RUN ||
			can_mode_global.channel[cid].mode != ChannelMode_COMM ||
			can_test_mode(&can_mode_global.channel[cid]) >= 2U) {
		return;
	}
	if (state->legacy->rx.is_arrived(cid) && state->legacy->rx.receive(cid, &data)) {
		can_rx_deliver(cid, &data);
	}
	can_tx_select(cid);
	if (line->tx.started && state->legacy->tx.is_done(cid)) {
		can_tx_event(cid, CAN_SENT);
	}
}

/* Both a batch and a halted CPU stop at the next event. */
static void limit_skip(const struct CanDeviceState *state, DeviceClockType *dev_clock)
{
	if (state->next_event == UINT64_MAX) {
		return;
	}
	uint64 interval = state->next_event > dev_clock->clock ? state->next_event - dev_clock->clock : 1U;
	if (interval < dev_clock->min_intr_interval) {
		dev_clock->min_intr_interval = interval;
	}
}

void device_supply_clock_can(DeviceClockType *dev_clock)
{
	struct CanDeviceState *state = can_device_state();
	if (state == NULL) {
		return;
	}
	uint64 clock = dev_clock->clock;
	bool poll = state->polling && clock >= state->next_poll;
	if (!state->dirty && !poll && state->active && clock < state->next_event) {
		/* A boundary can publish a new arrival even when the port was idle. */
		for (uint32 mask = state->active; mask != 0; mask &= mask - 1U) {
			CanLine *line = &state->line[__builtin_ctz(mask)];
			uint64 ns = state->ops->next_event(line->port).ns;
			if (ns != UINT64_MAX) {
				uint64 next = can_clock_at(ns);
				if (next < state->next_event) {
					state->next_event = next;
				}
			}
		}
	}
	if (!state->dirty && !poll && clock < state->next_event) {
		limit_skip(state, dev_clock);
		return;
	}
	state->clock = clock;
	state->next_event = UINT64_MAX;
	state->changed = state->dirty || poll;
	if (poll) {
		state->next_poll = clock + state->poll_period - clock % state->poll_period;
	}
	for (CanChannelIdType cid = 0; cid < CAN_CHANNEL_NUM; cid++) {
		CanLine *line = &state->line[cid];
		if (state->dirty) {
			can_line_update(cid);
		}
		if (line->legacy && can_test_mode(&state->mode_global.channel[cid]) < 2U) {
			if (poll) {
				poll_legacy(state, cid);
			}
			continue;
		}
		if (!line->bus_state && !line->tx.pending && !state->dirty && !state->changed) {
			continue;
		}
		uint64 next = can_line_events(cid);
		if (next < state->next_event) {
			state->next_event = next;
		}
	}
	if (state->changed) {
		can_intr_run();
	}
	state->dirty = FALSE;
	if (state->polling && state->next_poll < state->next_event) {
		state->next_event = state->next_poll;
	}
	limit_skip(state, dev_clock);
}

static Std_ReturnType can_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data)
{
	uint32 off = (addr - region->start);
	can_register_mapping_read_data(addr, 1U);
	*data = *((uint8*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType can_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data)
{
	uint32 off = (addr - region->start);
	can_register_mapping_read_data(addr, 2U);
	*data = *((uint16*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType can_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data)
{
	uint32 off = (addr - region->start);
	can_register_mapping_read_data(addr, 4U);
	*data = *((uint32*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType can_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data)
{
	uint32 off = (addr - region->start);

	*((uint8*)(&region->data[off])) = data;
	can_device_state()->dirty = TRUE;
	can_register_mapping_write_data(addr, 1U);

	return STD_E_OK;
}
static Std_ReturnType can_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data)
{
	uint32 off = (addr - region->start);
	*((uint16*)(&region->data[off])) = data;
	can_device_state()->dirty = TRUE;
	can_register_mapping_write_data(addr, 2U);
	return STD_E_OK;
}
static Std_ReturnType can_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data)
{
	uint32 off = (addr - region->start);
	*((uint32*)(&region->data[off])) = data;
	can_device_state()->dirty = TRUE;
	can_register_mapping_write_data(addr, 4U);
	return STD_E_OK;
}
static Std_ReturnType can_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data)
{
	uint32 off = (addr - region->start);
	*data = &region->data[off];
	return STD_E_OK;
}

