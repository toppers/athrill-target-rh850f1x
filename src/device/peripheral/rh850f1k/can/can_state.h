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
#ifndef _CAN_STATE_H_
#define _CAN_STATE_H_

#include "can_mode_global.h"
#include "can_rule.h"
#include "can_tx.h"
#include "mpu_types.h"
#include "athrill_device_bus.h"

typedef struct {
	uint32 rule_num;
	CanRxRuleType *rule[CAN_RX_UNIT_RULE_MAX];
} CanRxChannelRuleType;

typedef struct {
	CanDataType data;
	CanTxHistoryDataType history;
	CanBufferIdxType index;
	bool pending;
	bool started;
	bool one_shot;
} CanTxRequest;

typedef struct {
	AthrillDeviceBusPort *port;
	uint64 request;
	uint64 end_clock;
	uint32 bus_state;
	bool legacy;
	bool alone;	/* told that nobody else is on the line */
	CanTxRequest tx;
} CanLine;

struct CanDeviceState {
	MpuAddressRegionType *region;
	const AthrillDeviceBusOps *ops;
	const CanBusOperationType *legacy;
	void *legacy_state;
	uint32 mhz;
	uint32 poll_period;
	uint64 next_poll;
	uint64 clock;
	bool dirty;
	bool polling;
	uint32 active;
	bool changed;
	bool msg_lost;
	uint64 next_event;
	CanLine line[CAN_CHANNEL_NUM];
	CanModeGlobalType mode_global;
	CanRxBufferControlType rx_buffer_control;
	CanTxBufferControlType tx_buffer_control;
	CanRxFifoControlType rx_fifo_control;
	CanTxRxFifoControlType txrx_fifo_control;
	CanTxQueueType tx_queue[CAN_CHANNEL_NUM];
	CanTxHistoryType tx_history[CAN_CHANNEL_NUM];
	CanRxRuleNumType 	rx_number;
	CanRxRuleTableType	rx_rule_table;
	CanRxChannelRuleType rules[CAN_CHANNEL_NUM];
	CanDataType staging[CAN_CHANNEL_NUM][CAN_TXRX_CHANNEL_FIFO_NUM];
};

static inline uint32 can_test_mode(const CanModeChannelType *channel)
{
	return (channel->control & (1U << 24U)) ? (channel->control >> 25U) & 3U : 0U;
}

struct CanDeviceState *can_device_state(void);
uint64 can_clock_at(uint64 ns);
uint64 can_time_ns(uint64 clock);
uint32 can_tx_interrupt_status(CanChannelIdType cid);
void can_line_init(struct CanDeviceState *state);
void can_line_close(struct CanDeviceState *state, bool reset);
void can_line_start(CanChannelIdType cid);
void can_line_cancel(CanChannelIdType cid);
void can_line_update(CanChannelIdType cid);
uint64 can_line_events(CanChannelIdType cid);
uint32 can_line_rate(CanChannelIdType cid);
#ifdef RH850_ENABLE_DEVICE_BUS_CAN
uint64 can_frame_duration(CanChannelIdType cid);
void can_bus_open(struct CanDeviceState *state, CanChannelIdType cid, const char *name);
void can_bus_submit(CanChannelIdType cid);
uint64 can_bus_events(CanChannelIdType cid);
#endif

#define can_mode_global (can_device_state()->mode_global)
#define can_rx_buffer_control (can_device_state()->rx_buffer_control)
#define can_tx_buffer_control (can_device_state()->tx_buffer_control)
#define can_rx_fifo_control (can_device_state()->rx_fifo_control)
#define can_txrx_fifo_control (can_device_state()->txrx_fifo_control)
#define can_tx_queue (can_device_state()->tx_queue)
#define can_tx_history (can_device_state()->tx_history)
#define can_rx_number (can_device_state()->rx_number)
#define can_rx_rule_table (can_device_state()->rx_rule_table)

#endif
