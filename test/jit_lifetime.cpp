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
#include "machine_group.h"

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>

extern "C" {
#include "cpu/jit/rh850_jit.h"
int live_jit_states(void);
}

static void require(bool ok, const char *message)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s, %d JIT states\n", message, live_jit_states());
		std::exit(1);
	}
}

struct Arguments {
	int count;
	const char **words;

	std::string console() const
	{
		for (int i = 0; i + 1 < count; i++) {
			if (std::string(words[i]) == "--console-log") {
				std::ifstream file(words[i + 1], std::ios::binary);
				return { std::istreambuf_iterator<char>(file), {} };
			}
		}
		return {};
	}
};

static void create(MachineGroup &group, const Arguments &arguments)
{
	require(group.parse(arguments.count, arguments.words, 0) && group.open_outputs(0) && group.create(0) == 0, "create");
}

static void start(MachineGroup &group, const Arguments &arguments)
{
	create(group, arguments);
	require(group.machine->start_background().exit_status == 0, "start");
}

static uint64 runs(MachineGroup &group)
{
	return rh850_jit_runs(&group.machine->cpu(), 0);
}

int main(int argc, const char *argv[])
{
	enum { OFF, ON, LONG, INVALID, FAULT, NUM };
	Arguments all[NUM]{};
	int found = -1;
	for (int i = 1; i < argc; i++) {
		if (std::string(argv[i]) == "--machine" && ++found < NUM) {
			all[found].words = &argv[i];
		}
		require(found >= 0 && found < NUM, "arguments");
		all[found].count++;
	}
	require(found == NUM - 1, "arguments");

	/* The state is there from the first batch on, with the JIT off, too. */
	for (int i = 0; i < 50; i++) {
		for (int which : { OFF, ON }) {
			MachineGroup group;
			start(group, all[which]);
			require(live_jit_states() == 0, "a state before the run");
			require(group.machine->run() == 0, "run");
			require(live_jit_states() == 1, "one state");
			require((runs(group) > 0) == (which != OFF), "the JIT runs as configured");
			group.machine.reset();
			require(live_jit_states() == 0, "a state is left after the machine");
		}
	}
	{
		MachineGroup created, failed;
		create(created, all[ON]);
		create(failed, all[INVALID]);
		require(failed.machine->start_background().exit_status != 0, "an invalid configuration starts");
	}
	require(live_jit_states() == 0, "a state is left after a machine that did not run");
	{
		MachineGroup group;
		start(group, all[FAULT]);
		require(group.machine->run() != 0 && runs(group) > 0 && live_jit_states() == 1, "a fault after the JIT ran");
	}
	require(live_jit_states() == 0, "a state is left after a machine that failed");

	/* A reset keeps the compiled code, and the output is that without the JIT. */
	std::string outputs[2];
	for (int which : { OFF, ON }) {
		MachineGroup group;
		start(group, all[which]);
		require(group.machine->run() == 0, "run");
		const CpuType &cpu = group.machine->cpu();
		const Rh850JitState *state = cpu.target_state.jit[0];
		const uint32 blocks = rh850_jit_blocks(&cpu, 0);
		const uint64 before = runs(group);
		require(group.machine->reset() == 0 && group.machine->run() == 0, "run after a reset");
		require(live_jit_states() == 1 && cpu.target_state.jit[0] == state, "the state after a reset");
		require(which == OFF || (runs(group) > before && blocks > 0 && rh850_jit_blocks(&cpu, 0) >= blocks),
			"the compiled blocks after a reset");
		outputs[which] = all[which].console();
	}
	require(!outputs[OFF].empty() && outputs[ON] == outputs[OFF], "the output after a reset");
	require(live_jit_states() == 0, "a state is left after a reset");

	/* The end of one machine does not touch the code of the other one, which runs. */
	{
		MachineGroup alone;
		start(alone, all[LONG]);
		require(alone.machine->run() == 0, "run");
	}
	const std::string expected = all[LONG].console();
	{
		MachineGroup survivor;
		start(survivor, all[LONG]);
		std::atomic<bool> finished{false};
		int status = -1;
		std::thread thread([&] {
			status = survivor.machine->run();
			finished = true;
		});
		int destroyed = 0;
		while (!finished) {
			MachineGroup group;
			start(group, all[ON]);
			require(group.machine->run() == 0, "run beside another machine");
			group.machine.reset();
			destroyed += finished ? 0 : 1;
		}
		thread.join();
		require(destroyed > 0, "no machine ended beside the other one");
		require(status == 0 && runs(survivor) > 0 && live_jit_states() == 1, "the other machine");
	}
	require(live_jit_states() == 0, "a state is left at the end");
	require(expected.size() > 1000 && all[LONG].console() == expected, "the output of the other machine");
	return 0;
}
