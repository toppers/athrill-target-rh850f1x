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
#include "device.h"
#include "cpuemu_ops.h"
#include "athrill_machine_thread.h"
#include "device_ex_serial_ops.h"
#include "concrete_executor/target/dbg_target_serial.h"
#include <stdio.h>
#include "std_device_ops.h"
#include "athrill_device.h"
#include "hakoniwa/athrill_hakoniwa.h"
#ifdef ATHRILL_ENABLE_JIT
#include "cpu/jit/rh850_jit.h"
#endif
#ifdef SERIAL_FIFO_ENABLE
#include "serial_fifo.h"
#endif /* SERIAL_FIFO_ENABLE */

#ifdef CONFIG_STAT_PERF

#define CPUEMU_DEV_TIMER_PROF_START()	profstat_start(&device->timer_prof)
#define CPUEMU_DEV_TIMER_PROF_END()		profstat_end(&device->timer_prof)
#define CPUEMU_DEV_SERIAL_PROF_START()	profstat_start(&device->serial_prof)
#define CPUEMU_DEV_SERIAL_PROF_END()		profstat_end(&device->serial_prof)
#define CPUEMU_DEV_INTR_PROF_START()	profstat_start(&device->intr_prof)
#define CPUEMU_DEV_INTR_PROF_END()		profstat_end(&device->intr_prof)
#else
#define CPUEMU_DEV_TIMER_PROF_START()
#define CPUEMU_DEV_TIMER_PROF_END()
#define CPUEMU_DEV_SERIAL_PROF_START()
#define CPUEMU_DEV_SERIAL_PROF_END()
#define CPUEMU_DEV_INTR_PROF_START()
#define CPUEMU_DEV_INTR_PROF_END()
#endif /* CONFIG_STAT_PERF */

static const DeviceExSerialOpType device_ex_serial_op = {
		.putchar = dbg_serial_putchar,
		.getchar = dbg_serial_getchar,
		.flush = NULL,
};
static const DeviceExSerialOpType device_ex_serial_tcp_op = {
		.putchar = dbg_serial_putchar_tcp,
		.getchar = dbg_serial_getchar_tcp,
		.flush = NULL,
};

static void device_serial_init(Rh850DeviceStateType *device)
{
	uint32 value;

	device_init_serial(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_SERIAL]);
	device->serial.ch1_ops = device_ex_serial_op;
	if (cpuemu_get_devcfg_value("DEVICE_CONFIG_SERIAL_CH1_SERVER_PORTNO", &value) == STD_E_OK) {
		printf("device_serial_init: server-portno=%u\n", value);
		if (dbg_serial_init_tcp(2U) != STD_E_OK || dbg_serial_open_tcp(1U, value) != STD_E_OK) {
			device->failed = TRUE;
			return;
		}
		device->serial.ch1_ops = device_ex_serial_tcp_op;
	}
	device_ex_serial_register_ops(1U, &device->serial.ch1_ops);
}

static void destroy_devices(void *context)
{
	Rh850DeviceStateType *device = context;
	device_destroy_intc(&device->intc);
	dbg_serial_destroy(&device->debugger);
	device_destroy_can();
}

#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
int target_machine_validate_config(void *machine, void *process_state_plugin)
{
	const char *keys[] = {
		"DEVICE_CONFIG_DEVICE_PLUGIN_0", "SERIAL_FILE_PATH",
		"DEVICE_CONFIG_SERIAL_FILFO_BASE_ADDR", "DEVICE_CONFIG_SERIAL_CH1_SERVER_PORTNO"
	};
	char *value;
	uint32 number;
	for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
		if (athrill_machine_get_devcfg_string(machine, keys[i], &value, FALSE) == STD_E_OK ||
				athrill_machine_get_devcfg_value(machine, keys[i], &number) == STD_E_OK ||
				athrill_machine_get_devcfg_value_hex(machine, keys[i], &number) == STD_E_OK) {
			fprintf(stderr, "ERROR: %s is unavailable for multiple machines\n", keys[i]);
			return -1;
		}
	}
	if (process_state_plugin != NULL) {
		fprintf(stderr, "ERROR: external device plugins are unavailable for multiple machines\n");
		return -1;
	}
#if !defined(RH850_ENABLE_DEVICE_BUS_CAN)
	if (athrill_machine_get_devcfg_value(machine, "DEBUG_FUNC_ENABLE_CAN", &number) == STD_E_OK && number != 0U) {
		fprintf(stderr, "ERROR: CAN requires RH850_ENABLE_DEVICE_BUS_CAN for multiple machines\n");
		return -1;
	}
#endif
	return 0;
}

void target_machine_finish(void)
{
	FILE *log = athrill_machine_diagnostics(athrill_current_thread_machine());
	fprintf(log, "RH850 end clock %llu\n", cpuemu_get_clock());
}

void target_machine_destroy(void)
{
	destroy_devices(&virtual_cpu.target_state.device);
#ifdef ATHRILL_ENABLE_JIT
	for (CoreIdType i = 0; i < CPU_CONFIG_CORE_NUM; i++) {
		rh850_jit_destroy(&virtual_cpu, i);
	}
#endif
}
#endif

void device_init(CpuType *cpu, DeviceClockType *dev_clock)
{
	Rh850DeviceStateType *device = &cpu->target_state.device;
	dev_clock->target_device = device;
	device->machine = athrill_current_thread_machine();
	device->process = TRUE;
#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	device->process = athrill_machine_is_process(device->machine);
#endif
	device->failed = FALSE;
	device->tick_every_clock = FALSE;
	if (device->process && athrill_hakoniwa_is_enabled()) {
		char *asset;
		device->tick_every_clock = cpuemu_get_devcfg_string("DEBUG_FUNC_HAKO_ASSET_NAME", &asset) == STD_E_OK;
	}
	device->debugger.file.in.file.fd = -1;
	device->debugger.file.in.file.isset = -1;
	device->debugger.file.out.file.fd = -1;
	device->debugger.file.out.file.isset = -1;
	if (device->process && athrill_machine_register_device_cleanup(device->machine, destroy_devices, device) != 0) {
		device->failed = TRUE;
		return;
	}

	dev_clock->clock = 0;
	dev_clock->intclock = 0;
	dev_clock->min_intr_interval = DEVICE_CLOCK_MAX_INTERVAL;
	dev_clock->can_skip_clock = FALSE;

	device_init_clock(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_CLOCK]);
	device_init_intc(cpu, &mpu_address_map.map[MPU_ADDRESS_REGION_INX_INTC1]);
	if (device->failed) {
		return;
	}
	device_init_timer(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_TIMER]);
	if (device->failed) {
		return;
	}
	device_init_digital(NULL);
	if (device->failed) {
		return;
	}

	device_serial_init(device);
	if (device->failed) {
		return;
	}

	cpuemu_get_devcfg_value("DEBUG_FUNC_ENABLE_CAN", &device->enable_can);
	device_init_can(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_CAN]);
	if (device->failed) {
		return;
	}
#ifdef SERIAL_FIFO_ENABLE
	if (device->process) {
		athrill_device_init_serial_fifo();
		for (uint32 ch = 0; ch < SERIAL_FIFO_MAX_CHANNEL_NUM; ch++) {
			AthrillSerialFifoType *fifo;
			athrill_device_get_serial_fifo_buffer(ch, &fifo);
			if (fifo != NULL && !fifo->disable_cpu_io) {
				device->tick_every_clock = TRUE;
				break;
			}
		}
	}
#endif /* SERIAL_FIFO_ENABLE */

#ifdef EXDEV_ENABLE
	if (device->process) {
		device_init_athrill_exdev();
		/* The core registers each loaded plugin as a dynamic DEVICE region. */
		for (uint32 i = 0; i < mpu_address_map.dynamic_map_num; i++) {
			if (mpu_address_map.dynamic_map[i].type == DEVICE) {
				device->tick_every_clock = TRUE;
				break;
			}
		}
	}
#endif /* EXDEV_ENABLE */
	return;
}

void device_reset(CpuType *cpu, DeviceClockType *dev_clock)
{
	/*
	 * Called by the core's cpuemu_reset() (Hakoniwa reset).  Reset only the
	 * emulated state; the serial TCP server, CAN transports, serial FIFO and
	 * external devices opened by device_init() live for the whole machine.
	 */
	dev_clock->clock = 0;
	dev_clock->intclock = 0;
	dev_clock->min_intr_interval = DEVICE_CLOCK_MAX_INTERVAL;
	dev_clock->can_skip_clock = FALSE;
	dev_clock->is_halt = FALSE;
	Rh850DeviceStateType *device = dev_clock->target_device;
	device->failed = FALSE;
	device->debugger.console_pending = FALSE;
	device_destroy_intc(&device->intc);

	device_init_clock(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_CLOCK]);
	device_init_intc(cpu, &mpu_address_map.map[MPU_ADDRESS_REGION_INX_INTC1]);
	if (device->failed) {
		return;
	}
	device_init_timer(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_TIMER]);
	/* device_init_serial() clears the per-channel operations. */
	device_init_serial(&mpu_address_map.map[MPU_ADDRESS_REGION_INX_SERIAL]);
	device_ex_serial_register_ops(1U, &device->serial.ch1_ops);
	device_reset_can();
	return;
}

void device_supply_clock(DeviceClockType *dev_clock)
{
	Rh850DeviceStateType *device = dev_clock->target_device;
#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	if (device->failed) {
		return;
	}
#endif
	/* A halted CPU skips as far as the other devices allow. */
	dev_clock->min_intr_interval = (device->tick_every_clock && !dev_clock->is_halt) ? 1U : DEVICE_CLOCK_MAX_INTERVAL;
	dev_clock->can_skip_clock = TRUE;

	CPUEMU_DEV_TIMER_PROF_START();
	device_supply_clock_digital(dev_clock);
	CPUEMU_DEV_TIMER_PROF_END();

	CPUEMU_DEV_TIMER_PROF_START();
	device_supply_clock_timer(dev_clock);
	CPUEMU_DEV_TIMER_PROF_END();

	CPUEMU_DEV_SERIAL_PROF_START();
	device_supply_clock_serial(dev_clock);
	CPUEMU_DEV_SERIAL_PROF_END();

	if (device->enable_can != 0) {
		CPUEMU_DEV_SERIAL_PROF_START();
		device_supply_clock_can(dev_clock);
		CPUEMU_DEV_SERIAL_PROF_END();
	}
#ifdef SERIAL_FIFO_ENABLE
	CPUEMU_DEV_INTR_PROF_START();
	if (device->process) {
		athrill_device_supply_clock_serial_fifo(dev_clock);
	}
	CPUEMU_DEV_INTR_PROF_END();
#endif /* SERIAL_FIFO_ENABLE */

#ifdef EXDEV_ENABLE
#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	if (device->process)
#endif
	{
		device_supply_clock_exdev(dev_clock);
	}
#endif /* EXDEV_ENABLE */
	CPUEMU_DEV_INTR_PROF_START();
	if (device->intc.pending != 0U || device->intc.active_since != 0U) {
		device_supply_clock_intc(dev_clock);
	}
	CPUEMU_DEV_INTR_PROF_END();

#ifdef ATHRILL_TARGET_SUPPORTS_MULTI_INSTANCE
	/* HALT can be the instruction immediately following this device tick. */
	if (!device->process && dev_clock->min_intr_interval != DEVICE_CLOCK_MAX_INTERVAL) {
		uint64 remaining = cpuemu_get_cpu_end_clock() - dev_clock->clock;
		if (remaining < dev_clock->min_intr_interval) {
			dev_clock->min_intr_interval = remaining;
		}
	}
#endif
	return;
}

void device_raise_int(uint16 intno)
{
	intc_raise_intr(intno);
}


