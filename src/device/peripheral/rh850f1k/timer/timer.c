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
#include "inc/timer.h"
#include "cpuemu_ops.h"
#include <stdio.h>
#include <limits.h>

static Std_ReturnType timer_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data);
static Std_ReturnType timer_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data);
static Std_ReturnType timer_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data);
static Std_ReturnType timer_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data);
static Std_ReturnType timer_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data);
static Std_ReturnType timer_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data);
static Std_ReturnType timer_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data);

const MpuAddressRegionOperationType	timer_memory_operation = {
		.get_data8 		= 	timer_get_data8,
		.get_data16		=	timer_get_data16,
		.get_data32		=	timer_get_data32,

		.put_data8 		= 	timer_put_data8,
		.put_data16		=	timer_put_data16,
		.put_data32		=	timer_put_data32,

		.get_pointer	= timer_get_pointer,
};


void device_init_timer(MpuAddressRegionType *region)
{
	int i;
	int j;
	uint32 value = 50000;

	(void)cpuemu_get_devcfg_value("DEVICE_CONFIG_TIMER_FD", &value);
	if (value == 0U) {
		fprintf(stderr, "ERROR: DEVICE_CONFIG_TIMER_FD must be positive\n");
		virtual_cpu.target_state.device.failed = TRUE;
		return;
	}

	Rh850TimerStateType *state = &virtual_cpu.target_state.device.timer;
	state->region = region;

	for (i = 0; i < TAUJ_UNIT_NUM; i++) {
		for (j = 0; j < TAUJ_CH_NUM; j++) {
			state->channels[i][j].next_clock = UINT64_MAX;
			state->channels[i][j].reg_cnt = 0xFFFFFFFF;
			state->channels[i][j].state = TIMER_STATE_STOP;
			state->channels[i][j].mode = TIMER_MODE_INTERVAL;
			state->channels[i][j].compare0 = 0;
			state->channels[i][j].fd = value;
			state->channels[i][j].start_clock = 0;
			state->channels[i][j].compare0_intno = TAUJ_INTNO(i, j);
		}
	}

	return;
}

static void update_count(TimerDeviceType *timer, uint64 clock)
{
	if (timer->state == TIMER_STATE_RUNNING) {
		timer->reg_cnt = timer->compare0 - (uint32)((clock - timer->start_clock) / timer->fd);
	}
}

static void ready_timer(TimerDeviceType *timer, uint64 clock)
{
	timer->state = TIMER_STATE_READY;
	timer->next_clock = clock + timer->fd - clock % timer->fd;
}

static inline void tick_timer(DeviceClockType *clock, TimerDeviceType *timer)
{
	if (clock->clock >= timer->next_clock) {
		if (timer->state == TIMER_STATE_READY) {
			timer->state = TIMER_STATE_RUNNING;
			timer->start_clock = timer->next_clock;
			timer->reg_cnt = timer->compare0;
			timer->next_clock += (uint64)timer->compare0 * timer->fd;
		}
		if (clock->clock >= timer->next_clock) {
			timer->reg_cnt = 0;
			device_raise_int(timer->compare0_intno);
			timer->state = TIMER_STATE_READY;
			timer->next_clock += timer->fd;
		}
	}
	if (timer->state != TIMER_STATE_STOP) {
		uint64 interval = timer->next_clock - clock->clock;
		if (interval < clock->min_intr_interval) {
			clock->min_intr_interval = interval;
		}
	}
}

void device_supply_clock_timer(DeviceClockType *dev_clock)
{
	Rh850TimerStateType *state = &dev_clock->target_device->timer;
	tick_timer(dev_clock, &state->channels[0][0]);
	tick_timer(dev_clock, &state->channels[0][1]);
	return;
}


static Std_ReturnType timer_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data)
{
	uint32 off = (addr - region->start);
	*data = *((uint8*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType timer_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data)
{
	uint32 off = (addr - region->start);
	*data = *((uint16*)(&region->data[off]));
	return STD_E_OK;
}

static Std_ReturnType timer_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data)
{
	Rh850TimerStateType *state = &virtual_cpu.target_state.device.timer;
	uint32 off = (addr - region->start);
	uint8 n;
	uint8 ch;
	*data = *((uint32*)(&region->data[off]));

	for (n = 0; n < TAUJ_UNIT_NUM; n++) {
		for (ch = 0; ch < TAUJ_CH_NUM; ch++) {
			if (addr == (TAUJCNT(n, ch) & region->mask)) {
				update_count(&state->channels[n][ch], cpuemu_get_clock());
				*data = state->channels[n][ch].reg_cnt;
				//printf("%s():n=%d ch=%d cnt=%u\n", __FUNCTION__, n, ch, *data);
				return STD_E_OK;
			}
		}
	}
	return STD_E_OK;
}
static Std_ReturnType timer_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data)
{
	Rh850TimerStateType *state = &virtual_cpu.target_state.device.timer;
	uint8 n;
	uint8 ch;
	uint32 off = (addr - region->start);
	*((uint8*)(&region->data[off])) = data;

	for (n = 0; n < TAUJ_UNIT_NUM; n++) {
		if (addr != (TAUJTS(n) & region->mask) && addr != (TAUJTT(n) & region->mask)) {
			continue;
		}
		for (ch = 0; ch < TAUJ_CH_NUM; ch++) {
			if ((data & (1U << ch)) != 0) {
				TimerDeviceType *timer = &state->channels[n][ch];
				uint64 clock = cpuemu_get_clock();
				update_count(timer, clock);
				if (addr == (TAUJTS(n) & region->mask)) {
					ready_timer(timer, clock);
				}
				else {
					timer->state = TIMER_STATE_STOP;
					timer->next_clock = UINT64_MAX;
				}
				return STD_E_OK;
			}
		}
	}
	return STD_E_OK;
}
static Std_ReturnType timer_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data)
{
	uint32 off = (addr - region->start);
	*((uint16*)(&region->data[off])) = data;

	return STD_E_OK;
}
static Std_ReturnType timer_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data)
{
	Rh850TimerStateType *state = &virtual_cpu.target_state.device.timer;
	uint8 n;
	uint8 ch;
	uint32 off = (addr - region->start);
	*((uint32*)(&region->data[off])) = data;

	for (n = 0; n < TAUJ_UNIT_NUM; n++) {
		for (ch = 0; ch < TAUJ_CH_NUM; ch++) {
			if (addr == (TAUJCDR(n, ch) & region->mask)) {
				TimerDeviceType *timer = &state->channels[n][ch];
				if (timer->state == TIMER_STATE_RUNNING) {
					uint64 clock = cpuemu_get_clock();
					update_count(timer, clock);
					ready_timer(timer, clock);
				}
				timer->compare0 = data;
				return STD_E_OK;
			}
		}
	}

	return STD_E_OK;
}
static Std_ReturnType timer_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data)
{
	uint32 off = (addr - region->start);
	*data = &region->data[off];
	return STD_E_OK;
}
