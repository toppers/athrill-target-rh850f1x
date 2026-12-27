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
#include "inc/serial.h"
#include "device.h"
#include "std_errno.h"
#include "mpu_types.h"
#include "device_ex_serial_ops.h"
#include "cpuemu_ops.h"
#include <stdio.h>



static Std_ReturnType serial_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data);
static Std_ReturnType serial_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data);
static Std_ReturnType serial_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data);
static Std_ReturnType serial_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data);
static Std_ReturnType serial_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data);
static Std_ReturnType serial_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data);
static Std_ReturnType serial_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data);

const MpuAddressRegionOperationType	serial_memory_operation = {
		.get_data8 		= 	serial_get_data8,
		.get_data16		=	serial_get_data16,
		.get_data32		=	serial_get_data32,

		.put_data8 		= 	serial_put_data8,
		.put_data16		=	serial_put_data16,
		.put_data32		=	serial_put_data32,

		.get_pointer	= serial_get_pointer,
};

#define SERIAL_SEND_TIME_DEFAULT		100U
#define SERIAL_RECEIVE_TIME_DEFAULT		1000U

void device_init_serial(MpuAddressRegionType *region)
{
	uint8 ch;
	Rh850SerialStateType *state = &virtual_cpu.target_state.device.serial;

	state->send_time = SERIAL_SEND_TIME_DEFAULT;
	state->receive_time = SERIAL_SEND_TIME_DEFAULT;
	(void)cpuemu_get_devcfg_value("DEVICE_CONFIG_SERIAL_SEND_TIME", &state->send_time);
	(void)cpuemu_get_devcfg_value("DEVICE_CONFIG_SERIAL_RECIVE_TIME", &state->receive_time);

	for (ch = 0; ch < UDnChannelNum; ch++) {
		state->channels[ch].id = ch;
		state->channels[ch].rx_intno = serial_rlin3x_get_rx_intno(ch);
		state->channels[ch].tx_intno = serial_rlin3x_get_tx_intno(ch);
		state->channels[ch].is_send_data = FALSE;
		state->channels[ch].ops = NULL;
		state->channels[ch].send_clock = 0U;
		state->channels[ch].receive_clock = 0U;
		state->channels[ch].is_send_enable = FALSE;
		state->channels[ch].is_read_enable = FALSE;
		state->channels[ch].is_reset_mode = TRUE;
		state->channels[ch].is_send_start_intr = TRUE;
		state->channels[ch].is_sending = FALSE;
		state->channels[ch].is_receiving = FALSE;
	}

	state->region = region;

	return;
}

static void serial_receive(Rh850SerialStateType *state, SerialDeviceType *serial)
{
	DeviceClockType *clock = serial->dev_clock;
	uint8 data;

	if (serial->ops == NULL || !serial->is_read_enable) {
		return;
	}
	if (!serial->is_receiving) {
		if (!serial->ops->getchar(serial->id, &data)) {
			return;
		}
		serial->is_receiving = TRUE;
		(void)serial_put_data8(state->region, CPU_CONFIG_CORE_ID_0, (RLIN3xLURDRL(serial->id) & state->region->mask), data);
		serial->receive_clock = clock->clock + state->receive_time + 1U;
	}
	else if (clock->clock >= serial->receive_clock) {
		device_raise_int(serial->rx_intno);
		serial->is_receiving = FALSE;
		/* Poll for the next character on the following clock. */
		clock->min_intr_interval = 1U;
		return;
	}
	uint64 interval = serial->receive_clock - clock->clock;
	if (interval < clock->min_intr_interval) {
		clock->min_intr_interval = interval;
	}
}

static void serial_send(Rh850SerialStateType *state, SerialDeviceType *serial)
{
	DeviceClockType *clock = serial->dev_clock;

	if (!serial->is_send_enable || (!serial->is_send_data && !serial->is_sending)) {
		return;
	}
	if (serial->send_clock == 0U) {
		serial->is_sending = TRUE;
		if (serial->ops != NULL && serial->ops->flush != NULL) {
			serial->ops->flush(serial->id);
		}
		serial->is_send_data = FALSE;
		if (serial->is_send_start_intr) {
			device_raise_int(serial->tx_intno);
		}
		serial->send_clock = clock->clock + (state->send_time ? state->send_time : 1U);
	}
	else if (clock->clock >= serial->send_clock) {
		if (!serial->is_send_start_intr) {
			device_raise_int(serial->tx_intno);
		}
		serial->is_sending = serial->is_send_start_intr && serial->is_send_data;
		serial->send_clock = 0U;
		if (serial->is_send_data) {
			clock->min_intr_interval = 1U;
		}
		return;
	}
	uint64 interval = serial->send_clock - clock->clock;
	if (interval < clock->min_intr_interval) {
		clock->min_intr_interval = interval;
	}
}

void device_supply_clock_serial(DeviceClockType *dev_clock)
{
	Rh850SerialStateType *state = &dev_clock->target_device->serial;
	SerialDeviceType *serial = &state->channels[UDnCH1];

	serial->dev_clock = dev_clock;
	serial_receive(state, serial);
	serial_send(state, serial);
}

void device_ex_serial_register_ops(uint8 channel, DeviceExSerialOpType *ops)
{
	virtual_cpu.target_state.device.serial.channels[channel].ops = ops;
	return;
}

static void serial_change_mode_reset(Rh850SerialStateType *state, MpuAddressRegionType *region, uint8 ch)
{
	uint32 off;

	/* RLN3nLTRC (not supported) */
	/* RLN3nLEST (not supported) */
	/* RLN3nLST */
	off = ((RLIN3xLST(ch)) - region->start);
	*((uint8*)(&region->data[off])) = 0x00;
	state->channels[ch].is_sending = FALSE;
	state->channels[ch].is_receiving = FALSE;

	/* RLN3nLUOER */
	off = (RLIN3xLUOER(ch) - region->start);
	*((uint8*)(&region->data[off])) = 0x00;
	state->channels[ch].is_read_enable = FALSE;
	state->channels[ch].is_send_enable = FALSE;

	state->channels[ch].receive_clock = 0U;
	state->channels[ch].send_clock = 0U;

	return;
}

static Std_ReturnType serial_get_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 *data)
{
	Rh850SerialStateType *state = &virtual_cpu.target_state.device.serial;
	uint32 off = (addr - region->start);
	uint8 ch = RLIN_GET_CHANNEL(addr);
	if (ch >= UDnChannelNum) {
		return STD_E_SEGV;
	}

	if (addr == RLIN3xLST(ch)) {
		*data = ((RLIN3x_LST_GET_URS(state->channels[ch].is_receiving) << RLIN3x_LST_URS_BIT) |
				(RLIN3x_LST_GET_UTS(state->channels[ch].is_sending) << RLIN3x_LST_UTS_BIT));
	}
	else {
		*data = *((uint8*)(&region->data[off]));
	}

	return STD_E_OK;
}
static Std_ReturnType serial_get_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 *data)
{
	uint32 off = (addr - region->start);
	*data = *((uint16*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType serial_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data)
{
	uint32 off = (addr - region->start);
	*data = *((uint32*)(&region->data[off]));
	return STD_E_OK;
}
static Std_ReturnType serial_put_data8(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 data)
{
	Rh850SerialStateType *state = &virtual_cpu.target_state.device.serial;
	uint32 off = (addr - region->start);
	*((uint8*)(&region->data[off])) = data;
	uint8 ch = RLIN_GET_CHANNEL(addr);
	if (ch >= UDnChannelNum) {
		return STD_E_SEGV;
	}

	if (addr == RLIN3xLUTDRL(ch)) {
		state->channels[ch].send_data = data;
		state->channels[ch].is_send_data = TRUE;
		if (state->channels[ch].ops != NULL) {
			(void)state->channels[ch].ops->putchar(ch, data);
		}
	}
	else if (addr == RLIN3xLCUC(ch)) {
		off = (RLIN3xLMST(ch) - region->start);
		*((uint8*)(&region->data[off])) = data;
		state->channels[ch].is_reset_mode = RLIN_ISMODE_RESET(data);
		if (state->channels[ch].is_reset_mode) {
			serial_change_mode_reset(state, region, ch);
		}
	}
	else if (addr == RLIN3xLUOER(ch)) {
		if (!(state->channels[ch].is_reset_mode)) {
			SerialDeviceType *serial = &state->channels[ch];
			bool read = RLIN3x_LUOER_ISSET_UROE(data);
			bool send = RLIN3x_LUOER_ISSET_UTOE(data);
			/* While disabled, store the remaining clocks instead of the deadline. */
			if (serial->is_receiving && read != serial->is_read_enable) {
				serial->receive_clock += read ? cpuemu_get_clock() : -cpuemu_get_clock();
			}
			if (serial->send_clock != 0U && send != serial->is_send_enable) {
				serial->send_clock += send ? cpuemu_get_clock() : -cpuemu_get_clock();
			}
			serial->is_read_enable = read;
			serial->is_send_enable = send;
		}
	}
	else if (addr == (RLIN3x_LUOR1(ch))) {
		state->channels[ch].is_send_start_intr = RLIN3x_LUOR1_ISSET_SEND_START_INTR(data);
	}


	return STD_E_OK;
}
static Std_ReturnType serial_put_data16(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint16 data)
{
	Rh850SerialStateType *state = &virtual_cpu.target_state.device.serial;
	uint32 off = (addr - region->start);
	*((uint16*)(&region->data[off])) = data;
	uint8 ch = RLIN_GET_CHANNEL(addr);
	if (ch >= UDnChannelNum) {
		return STD_E_SEGV;
	}

	if (addr == RLIN3xLUTDRL(ch)) {
		state->channels[ch].send_data = (uint8)data;
		state->channels[ch].is_send_data = TRUE;
	}

	return STD_E_OK;
}
static Std_ReturnType serial_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data)
{
	uint32 off = (addr - region->start);
	*((uint32*)(&region->data[off])) = data;
	return STD_E_OK;
}
static Std_ReturnType serial_get_pointer(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint8 **data)
{
	uint32 off = (addr - region->start);
	*data = &region->data[off];
	return STD_E_OK;
}

