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
#include "machine/athrill_machine.h"
#include <algorithm>
#include <cstdlib>
#include <random>
#include <vector>

extern "C" {
#include "device.h"
#include "intc.h"
#include "inc/timer.h"
#include "inc/serial.h"
#include "std_cpu_ops.h"
}

static constexpr uint8 channel = UDnCH1;
static constexpr uint32 end_clock = 22000;
static uint32 received;

static std_bool receive(uint8, uint8 *data)
{
	if (received == 4) {
		return FALSE;
	}
	*data = 'a' + received++;
	return TRUE;
}

static std_bool send(uint8, uint8)
{
	return TRUE;
}

struct Access {
	uint32 clock;
	uint32 addr;
	uint32 value;
};

struct Event {
	uint32 clock;
	uint32 interrupt;
	uint32 count;
	uint8 status;
	uint8 data;
	bool operator==(const Event &other) const
	{
		return clock == other.clock && interrupt == other.interrupt &&
			count == other.count && status == other.status && data == other.data;
	}
};

static void check(bool ok)
{
	if (!ok) {
		std::abort();
	}
}

static std::vector<Event> run(const std::vector<Access> &script, uint32 fd, uint32 delay, bool sparse)
{
	auto &clock = AthrillMachine::current().clock.device_clock;
	auto &device = virtual_cpu.target_state.device;
	auto &cpu = virtual_cpu.cores[0].core;
	static DeviceExSerialOpType ops = {send, receive, nullptr};
	received = 0;
	cpu_reset(0);
	device_reset(&virtual_cpu, &clock);
	check(mpu_put_data8(0, RLIN3xLURDRL(channel), 0) == STD_E_OK);
	device.timer.channels[0][0].fd = fd;
	device.serial.send_time = delay;
	device.serial.receive_time = delay;
	device_ex_serial_register_ops(channel, &ops);
	for (uint32 irq : {TAUJ_INTNO(0, 0), RLIN31_TX_INTNO, RLIN31_RX_INTNO}) {
		check(mpu_put_data16(0, IC_ADDRESS(irq), 2) == STD_E_OK);
	}
	uint32 *regs = sys_get_cpu_base(&cpu.reg)->r;
	regs[SYS_REG_PSW] = 0;
	std::vector<Event> trace;
	size_t index = 0;
	uint64 next = 0;
	for (clock.clock = 0; clock.clock < end_clock; ++clock.clock) {
		uint32 now = clock.clock;
		if (!sparse || now == next) {
			device_supply_clock(&clock);
			check(clock.min_intr_interval > 0);
			next = clock.min_intr_interval == DEVICE_CLOCK_MAX_INTERVAL ? end_clock : now + clock.min_intr_interval;
			auto *irq = device.intc.control->current_exception;
			if (irq != nullptr) {
				trace.push_back({now, irq->data.intno, 0, 0, 0});
				/* The handler returns on this clock, ending the batch. */
				regs[SYS_REG_PSW] = regs[SYS_REG_EIPSW];
				intc_clr_ei(0);
				next = now + 1;
			}
		}
		while (index < script.size() && script[index].clock == now) {
			const auto &op = script[index++];
			if (op.addr == TAUJCDR(0, 0)) {
				check(mpu_put_data32(0, op.addr, op.value) == STD_E_OK);
			}
			else if (op.addr != 0) {
				check(mpu_put_data8(0, op.addr, op.value) == STD_E_OK);
			}
			Event sample = {now, 0, 0, 0, 0};
			check(mpu_get_data32(0, TAUJCNT(0, 0), &sample.count) == STD_E_OK);
			check(mpu_get_data8(0, RLIN3xLST(channel), &sample.status) == STD_E_OK);
			check(mpu_get_data8(0, RLIN3xLURDRL(channel), &sample.data) == STD_E_OK);
			trace.push_back(sample);
			next = now + 1;
		}
	}
	check(index == script.size());
	return trace;
}

static void compare(const std::vector<Access> &script, uint32 fd, uint32 delay)
{
	auto dense = run(script, fd, delay, false);
	auto sparse = run(script, fd, delay, true);
	auto mismatch = std::mismatch(dense.begin(), dense.end(), sparse.begin(), sparse.end());
	if (mismatch.first != dense.end() || mismatch.second != sparse.end()) {
		fprintf(stderr, "fd=%u delay=%u dense clock=%u sparse clock=%u\n", fd, delay,
			mismatch.first == dense.end() ? end_clock : mismatch.first->clock,
			mismatch.second == sparse.end() ? end_clock : mismatch.second->clock);
		if (mismatch.first != dense.end() && mismatch.second != sparse.end()) {
			fprintf(stderr, "dense irq=%u cnt=%u status=%u data=%u, sparse irq=%u cnt=%u status=%u data=%u\n",
				mismatch.first->interrupt, mismatch.first->count, mismatch.first->status, mismatch.first->data,
				mismatch.second->interrupt, mismatch.second->count, mismatch.second->status, mismatch.second->data);
		}
		std::exit(1);
	}
}

int main()
{
	virtual_cpu.core_id_num = 1;
	cpu_init();
	auto &clock = AthrillMachine::current().clock.device_clock;
	device_init(&virtual_cpu, &clock);
	check(!clock.target_device->failed);
	const uint32 enable = RLIN3xLUOER(channel);
	const uint32 tx = RLIN3xLUTDRL(channel);
	const uint32 mode = RLIN3x_LUOR1(channel);
	std::mt19937 random(60);
	for (uint32 fd : {1U, 3U, 10U}) {
		for (uint32 count : {0U, 1U, 5U, 1000U}) {
			std::vector<Access> timer = {
				{1, TAUJCDR(0, 0), count}, {2, TAUJTS(0), 1}, {17, 0, 0},
				{31, TAUJTT(0), 1}, {39, 0, 0}, {41, TAUJTS(0), 1},
				{63, TAUJCDR(0, 0), 5}, {77, 0, 0}, {99, TAUJCDR(0, 0), count}
			};

			compare(timer, fd, 7);
			for (uint32 start : {0U, 1U}) {
				std::vector<Access> serial = {
					{1, RLIN3xLCUC(channel), 1}, {2, enable, 3}, {3, mode, start},
					{4, tx, 'A'}, {6, tx, 'B'}, {8, enable, 0}, {15, enable, 3},
					{26, 0, 0}, {40, 0, 0}, {55, 0, 0}
				};
				compare(serial, fd, 7);
				serial.insert(serial.end(), timer.begin(), timer.end());
				std::stable_sort(serial.begin(), serial.end(), [](Access a, Access b) { return a.clock < b.clock; });
				compare(serial, fd, 7);
				compare(serial, fd, 0);
				const uint32 addresses[] = {TAUJTS(0), TAUJTT(0), TAUJCDR(0, 0), tx, enable, mode, 0};
				for (uint32 now = 120; now < 2000; now += 1 + random() % 27) {
					uint32 addr = addresses[random() % 7];
					uint32 value = addr == TAUJCDR(0, 0) ? random() % 12 : random() % 4;
					serial.push_back({now, addr, value});
				}
				compare(serial, fd, 11);
			}
		}
	}
	device_destroy_intc(&clock.target_device->intc);
	device_destroy_can();
}
