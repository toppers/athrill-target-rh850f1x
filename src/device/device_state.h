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
#ifndef _DEVICE_STATE_H_
#define _DEVICE_STATE_H_

#include "std_types.h"
#include "mpu_config.h"
#include "cpu_dec/op_dec.h"
#include "device/mpu/mpu_types.h"
#include "device/peripheral/target/device_ex_serial_ops.h"
#ifdef CONFIG_STAT_PERF
#include "std_device_ops.h"
#endif

struct DbgSerialTcp;
struct CanDeviceState;	/* device/peripheral/rh850f1k/can/can_state.h */

typedef struct {
	uint8 intc1[MPU_ADDRESS_REGION_SIZE_INX_INTC1 * CPU_CONFIG_CORE_NUM];
	uint8 intc2[MPU_ADDRESS_REGION_SIZE_INX_INTC2 * CPU_CONFIG_CORE_NUM];
	uint8 timer[MPU_ADDRESS_REGION_SIZE_INX_TIMER];
	uint8 serial[MPU_ADDRESS_REGION_SIZE_INX_SERIAL];
	uint8 can[MPU_ADDRESS_REGION_SIZE_INX_CAN];
	uint8 clock[MPU_ADDRESS_REGION_SIZE_INX_CLOCK];
	uint8 ph0[MPU_ADDRESS_REGION_SIZE_INX_PH0];
	uint8 ph1[MPU_ADDRESS_REGION_SIZE_INX_PH1];
} Rh850RegisterMemoryType;

typedef enum {
	TIMER_STATE_STOP,
	TIMER_STATE_READY,
	TIMER_STATE_RUNNING
} TimerStateType;

typedef enum {
	TIMER_MODE_FREERUN,
	TIMER_MODE_INTERVAL
} TimerModeType;

typedef struct {
	uint64				next_clock;
	uint32				reg_cnt;
	TimerStateType 		state;
	TimerModeType 		mode;
	uint32 				compare0;
	uint32 				compare0_intno;
	uint64 				start_clock;
	uint32 				fd;
} TimerDeviceType;

typedef struct {
	uint64					receive_clock;
	uint16 					id;
	uint16 					rx_intno;
	uint16					tx_intno;
	uint64					send_clock;
	std_bool					is_send_data;
	uint8 					send_data;
	DeviceExSerialOpType 	*ops;
	struct DeviceClockType 		*dev_clock;
	std_bool					is_send_enable;
	std_bool					is_read_enable;
	std_bool					is_reset_mode;
	std_bool					is_send_start_intr;
	std_bool					is_sending;
	std_bool					is_receiving;
} SerialDeviceType;

#define DBG_SERIAL_CHANNEL_NUM	4U
#define DBG_SERIAL_BUFFER_SIZE	1024U

typedef struct {
	uint32 count;
	uint32 write_off;
	uint32 read_off;
	uint8  buffer[DBG_SERIAL_BUFFER_SIZE];
} DbgSerialFifoType;

typedef struct {
	int isset;
	char path[4096];
	int fd;
} SerialFileType;

typedef struct {
	SerialFileType 	file;
	int				read_off;
} SerialFileReaderType;

typedef struct {
	SerialFileType 	file;
	int				write_off;
} SerialFileWriterType;

typedef struct {
	SerialFileReaderType in;
	SerialFileWriterType out;
} SerialDeviceFileType;
#define DBG_SERIAL_CACHE_BUFFER_SIZE	(1024)
typedef struct {
	uint32 count;
	uint32 off;
	uint32 rcheck_count;
	uint32 wcheck_count;
	uint8  buffer[DBG_SERIAL_CACHE_BUFFER_SIZE];
} DbgSerialCacheBufferType;

#define TAUJ_UNIT_NUM	2
#define TAUJ_CH_NUM		2
#define UDnChannelNum	4

typedef struct {
	struct ExceptionController *control;
	uint32 pending;
	uint64 active_since;
	MpuAddressRegionType *region;
} Rh850IntcStateType;

typedef struct {
	TimerDeviceType channels[TAUJ_UNIT_NUM][TAUJ_CH_NUM];
	MpuAddressRegionType *region;
} Rh850TimerStateType;

typedef struct {
	SerialDeviceType channels[UDnChannelNum];
	MpuAddressRegionType *region;
	uint32 send_time;
	uint32 receive_time;
	DeviceExSerialOpType ch1_ops;
} Rh850SerialStateType;

typedef struct {
	MpuAddressRegionType *region;
} Rh850ClockStateType;

typedef struct {
	uint8 *psw;
	uint8 prev_value;
} Rh850DigitalStateType;

typedef struct {
	DbgSerialFifoType fifo[DBG_SERIAL_CHANNEL_NUM];
	std_bool console_pending;
	SerialDeviceFileType file;
	DbgSerialCacheBufferType write_cache[DBG_SERIAL_CHANNEL_NUM];
	DbgSerialCacheBufferType read_cache[DBG_SERIAL_CHANNEL_NUM];
	struct DbgSerialTcp *tcp;
	uint8 channel_num;
} Rh850DebuggerStateType;

/* The state of a machine's devices. */
typedef struct TargetDeviceState {
	void *machine;
	std_bool failed;
	std_bool process;
	uint32 core_count;
	uint32 enable_can;
	std_bool tick_every_clock;
	Rh850IntcStateType intc;
	Rh850TimerStateType timer;
	Rh850SerialStateType serial;
	Rh850ClockStateType clock;
	Rh850DigitalStateType digital;
	Rh850DebuggerStateType debugger;
#ifdef CONFIG_STAT_PERF
	ProfStatType timer_prof;
	ProfStatType serial_prof;
	ProfStatType intr_prof;
#endif
	Rh850RegisterMemoryType registers;
	struct CanDeviceState	*can;	/* NULL: the machine has no CAN */
} Rh850DeviceStateType;

#endif /* _DEVICE_STATE_H_ */
