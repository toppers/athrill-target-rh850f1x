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
#include "cpu.h"
#include "device.h"
#include "can.h"
#include "cpuemu_ops.h"
#include "athrill_machine_thread.h"
#include "athrill_can_frame.h"
#include "mapping/can_register.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
	if (!(expr)) { \
		fprintf(stderr, "line %d at %llu ns: %s\n", __LINE__, (unsigned long long)now, #expr); \
		exit(1); \
	} \
} while (0)

extern MpuAddressRegionOperationType can_memory_operation;
extern const AthrillDeviceBusModule *athrill_device_bus_module(void);

typedef struct {
	CpuType cpu;
	MpuAddressRegionType region;
	uint8 memory[0x8000];
	unsigned irq[300];
	DeviceClockType clock;
} Node;

static Node nodes[2];
static Node *node;
static const AthrillDeviceBusModule *module;
static AthrillDeviceBus *bus;
static uint64 now;
static const char *config;
static unsigned channel;

CpuType *athrill_current_cpu(void)
{
	return &node->cpu;
}

void *athrill_current_thread_machine(void)
{
	return node;
}

AthrillMachineDeviceBus athrill_machine_device_bus(void *machine)
{
	return (AthrillMachineDeviceBus){module->ops, bus, (Node *)machine - nodes};
}

uint32 cpuemu_get_cpu_frequency(void)
{
	return node->cpu.cpu_freq;
}

Std_ReturnType cpuemu_get_devcfg_value(const char *key, uint32 *value)
{
	return STD_E_NOENT;
}

Std_ReturnType cpuemu_get_devcfg_string(const char *key, char **value)
{
	char name[32];
	snprintf(name, sizeof(name), "DEVICE_CONFIG_CAN%u_BUS", channel);
	if (bus && !strcmp(key, name)) {
		*value = "line";
		return STD_E_OK;
	}
	return STD_E_NOENT;
}

void device_raise_int(uint16 number)
{
	CHECK(number < 300);
	node->irq[number]++;
}

static void put(uint32 addr, uint32 value)
{
	CHECK(can_memory_operation.put_data32(&node->region, 0, addr, value) == STD_E_OK);
}

static void byte(uint32 addr, uint8 value)
{
	CHECK(can_memory_operation.put_data8(&node->region, 0, addr, value) == STD_E_OK);
}

static uint32 get(uint32 addr)
{
	uint32 value;
	CHECK(can_memory_operation.get_data32(&node->region, 0, addr, &value) == STD_E_OK);
	return value;
}

static uint8 status(unsigned index)
{
	uint8 value;
	CHECK(can_memory_operation.get_data8(&node->region, 0, CAN_REG_RSCANnTMSTSp(index), &value) == STD_E_OK);
	return value;
}

static void tick_clock(unsigned index, uint64 clock)
{
	node = &nodes[index];
	node->clock.clock = clock;
	node->clock.min_intr_interval = UINT64_MAX;
	device_supply_clock_can(&node->clock);
}

static void tick(unsigned index, uint64 ns)
{
	tick_clock(index, (ns * nodes[index].cpu.cpu_freq + 999U) / 1000U);
}

static void advance(unsigned usec)
{
	Node *saved = node;
	for (unsigned i = 0; i < usec; i++) {
		now += 1000U;
		if (bus) {
			module->work(bus, (AthrillSimTime){now});
		}
		tick(0, now);
		tick(1, now);
	}
	node = saved;
}

static void begin(unsigned cid, bool connected)
{
	channel = cid;
	now = 0;
	if (connected) {
		bus = module->create(config, 2, 1000U);
		CHECK(bus);
	}
	for (unsigned i = 0; i < 2; i++) {
		node = &nodes[i];
		memset(node, 0, sizeof(*node));
		node->cpu.target_state.device.enable_can = 1U;
		node->cpu.cpu_freq = i ? 83U : 160U;
		node->region.start = RSCANn_base;
		node->region.data = node->memory;
		node->region.size = sizeof(node->memory);
		device_init_can(&node->region);
	}
	if (bus) {
		CHECK(module->ready(bus));
	}
}

static void end(void)
{
	for (unsigned i = 0; i < 2; i++) {
		node = &nodes[i];
		device_destroy_can();
		CHECK(!node->cpu.target_state.device.can);
	}
	if (bus) {
		module->destroy(bus);
		bus = NULL;
	}
}

static void setup(unsigned mode, bool buffer_priority, uint32 id, uint32 mask)
{
	unsigned cid = channel;
	put(CAN_REG_RSCANnGCTR, 1);
	put(CAN_REG_RSCANnGCFG, 16U | buffer_priority);
	put(CAN_REG_RSCANnCmCTR(cid), 1);
	put(CAN_REG_RSCANnCmCFG(cid), 0x003a0001);
	put(CAN_REG_RSCANnGAFLCFG0, cid < 4 ? 1U << (24U - cid * 8U) : 0);
	put(CAN_REG_RSCANnGAFLCFG1, cid >= 4 ? 1U << (24U - (cid - 4U) * 8U) : 0);
	put(CAN_REG_RSCANnGAFLECTR, 0x100);
	put(CAN_REG_RSCANnGAFLIDj(0), id);
	put(CAN_REG_RSCANnGAFLMj(0), mask);
	put(CAN_REG_RSCANnGAFLP0j(0), 0x1230000);
	put(CAN_REG_RSCANnGAFLP1j(0), 1U << (8U + cid * 3U));
	put(CAN_REG_RSCANnGAFLECTR, 0);
	put(CAN_REG_RSCANnCFCCk(cid * 3U), 0x1200);
	put(CAN_REG_RSCANnTHLCCm(cid), 0x700);
	put(CAN_REG_RSCANnGCTR, 0);
	put(CAN_REG_RSCANnCmCTR(cid), mode);
	CHECK(get(CAN_REG_RSCANnCmSTS(cid)) & 128U);
	put(CAN_REG_RSCANnCFCCk(cid * 3U), 0x1203);
	put(CAN_REG_RSCANnTHLCCm(cid), 0x701);
}

static void message(unsigned index, uint32 id, uint32 label, uint32 payload)
{
	put(CAN_REG_RSCANnTMIDp(index), id | 0x20000000U);
	put(CAN_REG_RSCANnTMPTRp(index), 0x40000000U | (label << 16U));
	for (unsigned i = 0; i < 4; i++) {
		byte(CAN_REG_RSCANnTMDF0p(index) + i, payload >> (8U * i));
	}
}

static void send(unsigned index, uint32 id, uint32 payload, uint8 control)
{
	message(index, id, index + 1U, payload);
	byte(CAN_REG_RSCANnTMCp(index), control);
}

static uint32 history(void)
{
	CHECK(!(get(CAN_REG_RSCANnTHLSTSm(channel)) & 1U));
	uint32 entry = get(CAN_REG_RSCANnTHLACCm(channel));
	put(CAN_REG_RSCANnTHLPCTRm(channel), 255);
	return entry;
}

static uint32 receive(uint32 id)
{
	unsigned fifo = channel * 3U;
	CHECK(!(get(CAN_REG_RSCANnCFSTSk(fifo)) & 1U));
	CHECK(get(CAN_REG_RSCANnCFIDk(fifo)) == id);
	CHECK(get(CAN_REG_RSCANnCFPTRk(fifo)) == 0x41230000U);
	uint32 data = get(CAN_REG_RSCANnCFDF0k(fifo));
	put(CAN_REG_RSCANnCFPCTRk(fifo), 255);
	put(CAN_REG_RSCANnCFSTSk(fifo), 0);
	return data;
}

static void driver(void)
{
	begin(0, TRUE);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	put(CAN_REG_RSCANnTHLCCm(0), 0x301);
	put(CAN_REG_RSCANnTXQCCm(0), 0x2f01);
	node = &nodes[1];
	setup(0, FALSE, 2, 0x800007ffU);
	tick(1, now);
	for (unsigned i = 0; i < 24U; i++) {
		node = &nodes[0];
		message(15, 2, i, i);
		put(CAN_REG_RSCANnTXQPCTRm(0), 255);
		tick(0, now);
		CHECK(get(CAN_REG_RSCANnTHLSTSm(0)) == 1);
		advance(300);
		node = &nodes[0];
		CHECK(history() == ((i << 8U) | 0x7cU));
		CHECK(node->irq[26] == i + 1U);
		CHECK(get(CAN_REG_RSCANnGTINTSTS0) == 16U);
		put(CAN_REG_RSCANnTHLSTSm(0), 0);
		node = &nodes[1];
		CHECK(receive(2) == i);
		CHECK(node->irq[25] == i + 1U);
	}
	end();
}

static void priorities(void)
{
	/* Increasing arbitration fields, including equal base IDs and the last extended ID. */
	const uint32 ids[] = {
		0x8003ffffU, 1U, 0x40000001U, 0x80040000U, 0xc0040000U,
		0x80040001U, 0x8007ffffU, 2U, 0x7ffU, 0x9fffffffU, 0xdfffffffU
	};
	begin(0, FALSE);
	for (unsigned i = 0; i < sizeof(ids) / sizeof(ids[0]); i++) {
		for (unsigned j = 0; j < sizeof(ids) / sizeof(ids[0]); j++) {
			node = &nodes[0];
			device_reset_can();
			setup(0x7000000U, FALSE, 0, 0);
			send(0, ids[i], 11, 1);
			send(1, ids[j], 22, 1);
			tick(0, now);
			CHECK(status(i <= j ? 0 : 1) == 9);
			advance(500);
			CHECK(history() == (i <= j ? 0x101 : 0x209));
			CHECK(history() == (i <= j ? 0x209 : 0x101));
			unsigned first = i <= j ? i : j;
			unsigned second = i <= j ? j : i;
			CHECK(receive(ids[first]) == ((ids[first] & 0x40000000U) ? 0 : (i <= j ? 11 : 22)));
			CHECK(receive(ids[second]) == ((ids[second] & 0x40000000U) ? 0 : (i <= j ? 22 : 11)));
		}
	}
	end();
}

static void fifo_order(void)
{
	for (unsigned cid = 0; cid < 6; cid++) {
		begin(cid, TRUE);
		for (unsigned priority = 0; priority < 2; priority++) {
			for (unsigned k = 0; k < 3; k++) {
				node = &nodes[0];
				device_reset_can();
				setup(0, priority, 0, 0);
				node = &nodes[1];
				device_reset_can();
				setup(0, FALSE, 0, 0);
				tick(1, now);
				node = &nodes[0];
				unsigned fifo = cid * 3U + k;
				unsigned link = 3U + 2U * k;
				unsigned other = cid * 16U + 6U;
				uint32 id = 0x80040001U;
				put(CAN_REG_RSCANnCFCCk(fifo), (link << 20U) | 0x11105U);
				put(CAN_REG_RSCANnCFIDk(fifo), id | 0x20000000U);
				put(CAN_REG_RSCANnCFPTRk(fifo), 0x405a0000U);
				put(CAN_REG_RSCANnCFDF0k(fifo), 0x78563412U);
				put(CAN_REG_RSCANnCFPCTRk(fifo), 255);
				send(other, 3, 7, 1);
				tick(0, now);
				CHECK((get(CAN_REG_RSCANnCFSTSk(fifo)) >> 8U) == 1);
				advance(600);
				CHECK((get(CAN_REG_RSCANnCFSTSk(fifo)) & 0x11U) == 0x11U);
				CHECK(get(CAN_REG_RSCANnCFTISTS) == (1U << fifo));
				uint32 fifo_entry = 0x5a02U | (link << 3U);
				uint32 buffer_entry = ((other + 1U) << 8U) | 0x31U;
				bool first = !priority || link < 6U;
				CHECK(history() == (first ? fifo_entry : buffer_entry));
				CHECK(history() == (first ? buffer_entry : fifo_entry));
				node = &nodes[1];
				CHECK(receive(first ? id : 3) == (first ? 0x78563412U : 7));
				CHECK(receive(first ? 3 : id) == (first ? 7 : 0x78563412U));
			}
		}
		end();
	}
}

static void simultaneous(uint32 *record, bool once)
{
	begin(0, TRUE);
	node = &nodes[0];
	setup(0x8000, FALSE, 0, 0);
	send(0, 0x80040000U, 42, once ? 5 : 1);
	tick(0, now);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	send(0, 1, 8, 1);
	tick(1, now);
	advance(1);
	node = &nodes[0];
	CHECK(get(CAN_REG_RSCANnCmERFL(0)) == 128U);
	CHECK(node->irq[24] == 1);
	CHECK(status(0) == (once ? 2 : 8));
	node = &nodes[1];
	CHECK(status(0) == 9);
	CHECK(get(CAN_REG_RSCANnTHLSTSm(0)) == 1);
	advance(600);
	node = &nodes[0];
	record[0] = receive(1);
	record[1] = status(0);
	record[2] = get(CAN_REG_RSCANnCmERFL(0));
	record[3] = get(CAN_REG_RSCANnTHLSTSm(0));
	node = &nodes[1];
	record[4] = history();
	record[5] = status(0);
	record[6] = get(CAN_REG_RSCANnCFSTSk(0));
	record[7] = once ? 0 : receive(0x80040000U);
	CHECK(record[0] == 8 && record[1] == (once ? 2 : 4));
	CHECK(record[5] == 4 && record[7] == (once ? 0 : 42));
	end();
}

static void replacement(void)
{
	begin(0, TRUE);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	send(0, 9, 9, 1);
	tick(0, now);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	send(0, 1, 1, 1);
	tick(1, now);
	advance(2);
	node = &nodes[0];
	send(1, 3, 3, 1);
	tick(0, now);
	advance(800);
	CHECK(history() == 0x209);
	CHECK(history() == 0x101);
	node = &nodes[1];
	CHECK(receive(3) == 3);
	CHECK(receive(9) == 9);
	end();
}

static void errors(void)
{
	begin(0, TRUE);
	node = &nodes[0];
	setup(0x700U, FALSE, 0, 0);
	send(0, 2, 1, 1);
	tick(0, now);
	node = &nodes[1];
	setup(0x3000000U, FALSE, 0, 0);
	send(0, 1, 2, 1);
	tick(1, now);
	advance(5000);
	CHECK(status(0) == 8);
	CHECK(get(CAN_REG_RSCANnCFSTSk(0)) & 2U);
	node = &nodes[0];
	CHECK(status(0) & 8);
	CHECK(get(CAN_REG_RSCANnCmSTS(0)) >> 24U == 128U);
	CHECK((get(CAN_REG_RSCANnCmSTS(0)) & 24U) == 8U);
	CHECK(get(CAN_REG_RSCANnCmERFL(0)) == 0x407U);
	CHECK(node->irq[24] != 0);
	CHECK(get(CAN_REG_RSCANnTHLSTSm(0)) == 1);
	put(CAN_REG_RSCANnCmERFL(0), 0);
	advance(400);
	CHECK(get(CAN_REG_RSCANnCmERFL(0)) == 0x401U);
	node = &nodes[1];
	put(CAN_REG_RSCANnCmCTR(0), 0);
	tick(1, now);
	advance(600);
	node = &nodes[0];
	CHECK(status(0) == 4);
	CHECK(get(CAN_REG_RSCANnCmSTS(0)) >> 24U == 127U);
	CHECK((get(CAN_REG_RSCANnCmSTS(0)) & 8U) == 0);
	end();

	begin(0, FALSE);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	send(0, 2, 1, 5);
	tick(0, now);
	advance(300);
	CHECK(status(0) == 2);
	CHECK(get(CAN_REG_RSCANnCmSTS(0)) >> 24U == 8U);
	CHECK(get(CAN_REG_RSCANnCmERFL(0)) == 0x401U);
	end();
}

static void aborts(void)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	tick(1, now);
	node = &nodes[0];
	setup(0x10000U, FALSE, 0, 0);
	put(CAN_REG_RSCANnTMIECy(0), 3);
	send(0, 1, 10, 1);
	send(1, 2, 20, 1);
	byte(CAN_REG_RSCANnTMCp(1), 2);
	CHECK(status(1) == 2);
	CHECK(get(CAN_REG_RSCANnTMTASTSy(0)) == 2);
	tick(0, now);
	advance(1);
	byte(CAN_REG_RSCANnTMCp(0), 2);
	CHECK(status(0) == 25);
	CHECK(get(CAN_REG_RSCANnTMTARSTSy(0)) == 1);
	advance(300);
	CHECK(status(0) == 6);
	CHECK(get(CAN_REG_RSCANnTMTCSTSy(0)) == 1);
	CHECK(get(CAN_REG_RSCANnTMTRSTSy(0)) == 0);
	CHECK((get(CAN_REG_RSCANnGTINTSTS0) & 3U) == 3U);
	CHECK(node->irq[26] != 0);
	CHECK(history() == 0x101);
	node = &nodes[1];
	CHECK(receive(1) == 10);
	end();
}

static void routing(void)
{
	begin(0, TRUE);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	tick(0, now);
	node = &nodes[1];
	setup(0, FALSE, 2, 0xc00007ffU);
	put(CAN_REG_RSCANnRMNB, 1);
	put(CAN_REG_RSCANnGAFLECTR, 0x100);
	put(CAN_REG_RSCANnGAFLP0j(0), 0x01238000U);
	put(CAN_REG_RSCANnGAFLP1j(0), 0x101);
	put(CAN_REG_RSCANnGAFLECTR, 0);
	put(CAN_REG_RSCANnGCTR, 0x200);
	put(CAN_REG_RSCANnRFCCx(0), 0x1103);
	put(CAN_REG_RSCANnCFCCk(0), 0x1103);
	tick(1, now);
	node = &nodes[0];
	send(0, 3, 1, 1);
	for (unsigned i = 1; i <= 5; i++) {
		send(i, 2, i, 1);
	}
	tick(0, now);
	advance(1600);
	node = &nodes[1];
	CHECK(get(CAN_REG_RSCANnRMNDy(0)) == 1);
	put(CAN_REG_RSCANnRMNDy(0), 0);
	CHECK(get(CAN_REG_RSCANnRMNDy(0)) == 0);
	CHECK(get(CAN_REG_RSCANnRMDF0q(0)) == 5);
	CHECK(get(CAN_REG_RSCANnRFSTSx(0)) == 0x40e);
	CHECK(get(CAN_REG_RSCANnCFSTSk(0)) == 0x40e);
	CHECK(get(CAN_REG_RSCANnRFISTS) == 1);
	CHECK(get(CAN_REG_RSCANnCFRISTS) == 1);
	CHECK(get(CAN_REG_RSCANnGERFL) & 2U);
	put(CAN_REG_RSCANnGERFL, 0);
	CHECK(!(get(CAN_REG_RSCANnGERFL) & 2U));
	CHECK(node->irq[22] && node->irq[23] && node->irq[25]);
	for (unsigned i = 1; i <= 4; i++) {
		CHECK(get(CAN_REG_RSCANnRFDF0x(0)) == i);
		put(CAN_REG_RSCANnRFPCTRx(0), 255);
		CHECK(receive(2) == i);
	}
	end();
}

static void dlc_filter(void)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 2, 0xc00007ffU);
	put(CAN_REG_RSCANnGCFG, 0x12);
	put(CAN_REG_RSCANnGCTR, 0x100);
	put(CAN_REG_RSCANnGAFLECTR, 0x100);
	put(CAN_REG_RSCANnGAFLP0j(0), 0x51230000U);
	put(CAN_REG_RSCANnGAFLECTR, 0);
	tick(1, now);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	send(0, 2, 9, 1);
	tick(0, now);
	advance(300);
	CHECK(status(0) == 4);
	node = &nodes[1];
	CHECK(get(CAN_REG_RSCANnCFSTSk(0)) == 1);
	CHECK(get(CAN_REG_RSCANnGERFL) == 1);
	CHECK(node->irq[22] == 1);
	end();
}

static void loopback(void)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	tick(1, now);
	for (unsigned mode = 2; mode <= 3; mode++) {
		node = &nodes[0];
		device_reset_can();
		setup(0x1000000U | (mode << 25U), FALSE, 0, 0);
		send(0, 2, mode, 1);
		tick(0, now);
		CHECK(node->clock.min_intr_interval > 1);
		advance(300);
		CHECK(receive(2) == mode);
		CHECK(status(0) == 4);
		node = &nodes[1];
		CHECK(get(CAN_REG_RSCANnCFSTSk(0)) == 1);
	}
	end();
}

static void remote_frames(void)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	tick(1, now);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	send(0, 0xc0040001U, 0xffff, 1);
	send(1, 0x40000001U, 0xaaaa, 1);
	tick(0, now);
	advance(500);
	CHECK(history() == 0x209);
	CHECK(history() == 0x101);
	node = &nodes[1];
	CHECK(receive(0x40000001U) == 0);
	CHECK(receive(0xc0040001U) == 0);
	end();
}

static void timing(bool crystal)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	tick(1, 0);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	put(CAN_REG_RSCANnGCFG, crystal ? 16 : 0);
	put(CAN_REG_RSCANnCmCFG(0), 0x003a0002);
	send(0, 2, 0x78563412, 1);
	tick_clock(0, 13);
	advance(1);
	const uint8 bytes[] = {0x12, 0x34, 0x56, 0x78};
	AthrillDeviceBusFrame frame = {
		.data = bytes,
		.size = 4,
		.as.can = {.id = 2, .length = 4}
	};
	uint32 rate = crystal ? 333333U : 833333U;
	uint64 end_ns = 81U + athrill_can_frame_ns(&frame, rate, 0);
	uint64 tx = (end_ns * 160U + 999U) / 1000U;
	uint64 rx = (end_ns * 83U + 999U) / 1000U;
	CHECK(nodes[0].clock.min_intr_interval == tx - 160U);
	CHECK(nodes[1].clock.min_intr_interval == rx - 83U);
	tick_clock(0, tx - 1U);
	CHECK(status(0) == 9);
	CHECK(node->clock.min_intr_interval == 1);
	tick_clock(1, rx - 1U);
	CHECK(get(CAN_REG_RSCANnCFSTSk(0)) == 1);
	CHECK(node->clock.min_intr_interval == 1);
	tick_clock(0, tx);
	CHECK(status(0) == 4);
	tick_clock(1, rx);
	CHECK(receive(2) == 0x78563412U);
	end();
}

static void queue_order(void)
{
	begin(0, FALSE);
	node = &nodes[0];
	setup(0x7000000U, FALSE, 0, 0);
	put(CAN_REG_RSCANnTXQCCm(0), 0x2201);
	for (unsigned i = 0; i < 3; i++) {
		message(15, 3 - i, i, i);
		put(CAN_REG_RSCANnTXQPCTRm(0), 255);
	}
	CHECK(get(CAN_REG_RSCANnTXQSTSm(0)) == 0x302);
	tick(0, now);
	advance(700);
	CHECK(get(CAN_REG_RSCANnTXQSTSm(0)) == 5);
	for (unsigned i = 0; i < 3; i++) {
		CHECK(receive(1 + i) == 2 - i);
		CHECK(history() == (((2U - i) << 8U) | ((13U + i) << 3U) | 4U));
	}
	end();
}

static void reset_pending(void)
{
	begin(0, TRUE);
	node = &nodes[1];
	setup(0, FALSE, 0, 0);
	tick(1, now);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	send(0, 4, 4, 1);
	tick(0, now);
	advance(1);
	CHECK(status(0) == 9);
	device_reset_can();
	CHECK(status(0) == 0);
	CHECK(get(CAN_REG_RSCANnCmSTS(0)) == 5);
	setup(0, FALSE, 0, 0);
	send(0, 5, 5, 1);
	tick(0, now);
	advance(600);
	CHECK(history() == 0x101);
	CHECK(get(CAN_REG_RSCANnTHLSTSm(0)) & 1U);
	node = &nodes[1];
	CHECK(receive(4) == 4);
	CHECK(receive(5) == 5);
	end();
}

/* Without a transport and a frame the channel must not limit how far a sleeping CPU skips. */
static void idle_channel(void)
{
	begin(0, FALSE);
	node = &nodes[0];
	setup(0, FALSE, 0, 0);
	tick(0, now);
	for (unsigned i = 0; i < 2; i++) {
		now += 1000U;
		tick(0, now);
		CHECK(node->clock.min_intr_interval == DEVICE_CLOCK_MAX_INTERVAL);
	}
	end();
}

/* Without DEBUG_FUNC_ENABLE_CAN the registers still answer. */
static void disabled(void)
{
	node = &nodes[0];
	node->cpu.target_state.device.enable_can = 0U;
	device_init_can(&node->region);
	CHECK(get(CAN_REG_RSCANnGSTS) == 5);
	put(CAN_REG_RSCANnGCTR, 1);
	CHECK(!(get(CAN_REG_RSCANnGSTS) & 4U));
	device_reset_can();
	CHECK(get(CAN_REG_RSCANnGSTS) == 5);
	device_destroy_can();
}

int main(int argc, char **argv)
{
	CHECK(argc == 2);
	config = argv[1];
	module = athrill_device_bus_module();
	driver();
	priorities();
	fifo_order();
	uint32 record[8];
	uint32 repeat[8];
	simultaneous(record, FALSE);
	simultaneous(repeat, FALSE);
	CHECK(!memcmp(record, repeat, sizeof(record)));
	simultaneous(record, TRUE);
	replacement();
	errors();
	aborts();
	routing();
	dlc_filter();
	loopback();
	remote_frames();
	timing(TRUE);
	timing(FALSE);
	queue_order();
	reset_pending();
	idle_channel();
	disabled();
	return 0;
}
