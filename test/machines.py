# /*
#  *  TOPPERS athrill
#  *     Athrill is a CPU emulator. Athrill was developed to easily
#  *     execute and debug embedded programs on virtual microcomputer.
#  *
#  *  Copyright (C) 2019 by Center for Embedded Computing Systems
#  *                          Graduate School of Informatics, Nagoya Univ., JAPAN
#  *  Copyright (C) 2019 by ESM, Inc.
#  *
#  *
#  *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
#  *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
#  *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
#  *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
#  *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
#  *      スコード中に含まれていること．
#  *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
#  *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
#  *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
#  *      の無保証規定を掲載すること．
#  *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
#  *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
#  *      と．
#  *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
#  *        作権表示，この利用条件および下記の無保証規定を掲載すること．
#  *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
#  *        報告すること．
#  *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
#  *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
#  *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
#  *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
#  *      免責すること．
#  *
#  *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
#  *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
#  *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
#  *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
#  *  の責任を負わない．
#  *
#  *  $Id$
#  */

"""Run RH850 timer interrupts in independent machines without a cross compiler."""
import argparse
import os
import time
from pathlib import Path
import re
import struct
import subprocess
import tempfile


def elf(code):
    # ELF32, one executable segment, a null symbol and the entry point.
    names = b"\0.text\0.symtab\0.strtab\0.shstrtab\0"
    symbols = bytes(16) + struct.pack("<IIIBBH", 1, 0, len(code), 0x12, 0, 1)
    strings = b"\0_start\0"
    text = 0x100
    sym = text + len(code)
    strings_at = sym + len(symbols)
    names_at = strings_at + len(strings)
    sections = (names_at + len(names) + 3) & ~3
    header = struct.pack("<16sHHIIIIIHHHHHH", b"\x7fELF\1\1\1", 2, 36, 1,
                         0, 52, sections, 0, 52, 32, 1, 40, 5, 4)
    segment = struct.pack("<8I", 1, text, 0, 0, len(code), len(code), 5, 4)
    data = (header + segment).ljust(text, b"\0") + code + symbols + strings + names
    return (data.ljust(sections, b"\0") + bytes(40)
            + struct.pack("<10I", 1, 1, 6, 0, text, len(code), 0, 0, 4, 0)
            + struct.pack("<10I", 7, 2, 0, 0, sym, len(symbols), 3, 1, 4, 16)
            + struct.pack("<10I", 15, 3, 0, 0, strings_at, len(strings), 0, 0, 1, 0)
            + struct.pack("<10I", 23, 3, 0, 0, names_at, len(names), 0, 0, 1, 0))


def mov(value, reg=1):
    return struct.pack("<HI", 0x620 + reg, value)


def store(offset, reg=2, word=False):
    # st.b or st.w reg, offset[r1]
    return struct.pack("<HH", (0x761 if word else 0x741) | (reg << 11), offset + word)


def print_byte(value):
    return mov(0xffce2040) + mov(value, 2) + store(0x24)


def timer_program(letter, period):
    # Unmask interrupt 80 at priority zero. Start TAUJ0 channel 0 and sleep.
    main = (print_byte(letter) + mov(0xffffb0a0) + store(0, 0)
            + mov(0xffe50000) + mov(period, 2) + store(0, word=True)
            + mov(1, 2) + store(0x54)
            + bytes.fromhex("e0876001 e0072001 e5fd"))  # ei, halt, br -4
    handler = print_byte(letter + 1) + bytes.fromhex("e0074801")  # eiret
    return elf(main.ljust(0x100, b"\0") + handler)


def counting_program(period):
    # The loop counts in r10, partly with interrupts disabled, and reads the timer every 256 rounds. Each interrupt prints
    # the count, r10, and the timer's count. So a tick that is late by one instruction changes the output.
    def add(value, reg): return struct.pack("<H", (reg << 11) | (0x12 << 5) | value)
    def load(offset, base, reg): return struct.pack("<HH", (reg << 11) | (0x39 << 5) | base, offset | 1)
    ei, di = bytes.fromhex("e0876001"), bytes.fromhex("e0076001")
    main = (mov(0xffffb0a0) + store(0, 0) + mov(0xffe50000) + mov(0xffe50000, 3) + mov(period, 2)
            + store(0, word=True) + mov(1, 2) + store(0x54) + mov(0xffce2040) + ei)
    body = add(1, 10) * 5 + di + add(1, 10) * 3 + ei + add(1, 10) * 2 + load(0x10, 3, 5)
    inner = add(1, 10) * 4 + add(31, 6)  # 31 is -1
    # mov 100, r6; inner; bne inner; body; br to the mov
    def branch(distance, condition):
        return struct.pack("<H", ((distance >> 4 & 31) << 11) | 0x580 | ((distance >> 1 & 7) << 4) | condition)
    loop = mov(100, 6) + inner + branch(-len(inner), 10) + body
    main += loop + branch(-len(loop), 5)
    handler = store(0x24, 10) + load(0x10, 3, 4) + store(0x24, 4) + bytes.fromhex("e0074801")
    assert len(main) <= 0x100
    return elf(main.ljust(0x100, b"\0") + handler)


def echo_program():
    # Unmask RLIN31 RX (122), leave reset, enable the receiver, and wait for input.
    main = (mov(0xffffb0f4) + store(0, 0) + mov(0xffce2040)
            + mov(1, 2) + store(0x0e) + mov(2, 2) + store(0x20)
            + mov(62, 2) + store(0x24) + bytes.fromhex("e0876001 e0072001 e5fd"))
    handler = bytes.fromhex("01172600") + store(0x24) + bytes.fromhex("e0074801")
    return elf(main.ljust(0x100, b"\0") + handler)


def machine(root, name, memory, program, clocks, divider=1, skip=1, module=None):
    image = root / (name + ".elf")
    if isinstance(program, bytes):
        image.write_bytes(program)
    else:
        image = program
    config = root / (name + ".cfg")
    config.write_text(f"DEVICE_CPU_FREQ 100\nDEVICE_CONFIG_TIMER_FD {divider}\n"
                      f"DEBUG_FUNC_ENABLE_SKIP_CLOCK {skip}\n")
    cpu = ["--cpu", module] if module else []
    return ["--machine", *cpu, "-c1", "-m", memory, "-d", config, f"-t{clocks}",
            "--console-log", root / (name + ".out"), "--log", root / (name + ".log"), image]


def run(host, root, *groups, options=(), status=0):
    args = [host, *options, *(word for group in groups for word in group)]
    result = subprocess.run(args, cwd=root, capture_output=True, timeout=60)
    assert result.returncode == status, (args, result.returncode, result.stdout, result.stderr)
    outputs = []
    for group in groups:
        console = group[group.index("--console-log") + 1].read_bytes()
        log = group[group.index("--log") + 1].read_text()
        clocks = re.findall(r"^RH850 end clock (\d+)$", log, re.M)
        outputs.append((console, int(clocks[0]) if clocks else None))
    return outputs, result.stderr


def pair(args, root):
    a = machine(root, "first", args.memory, timer_program(65, 67), 5000, divider=3)
    b = machine(root, "second", args.memory, timer_program(88, 41), 12000, divider=5)
    expected = [run(args.host, root, group)[0][0] for group in (a, b)]
    for (data, clock), initial, tick, limit in zip(expected, (b"A", b"X"), (b"B", b"Y"), (5000, 12000)):
        assert data == initial + tick * (len(data) - 1) and len(data) > 10, data
        assert clock == limit, clock
    for group in (a, b):
        config = group[group.index("-d") + 1]
        original = config.read_text()
        config.write_text(original.replace("SKIP_CLOCK 1", "SKIP_CLOCK 0"))
        assert run(args.host, root, group)[0][0] == expected[(a, b).index(group)]
        config.write_text(original)
    for _ in range(10):
        assert run(args.host, root, a, b)[0] == expected
    if args.module:
        assert run(args.host, root, a, [b[0], "--cpu", args.module, *b[1:]])[0] == expected
    # Both cores share their machine's serial port and start at the entry point.
    code = elf(print_byte(67) + bytes.fromhex("e0072001 e5fd"))
    two = machine(root, "dual", args.memory, code, 100)
    two[1] = "-c2"
    assert run(args.host, root, two, b)[0] == [(b"CC", 100), expected[1]]
    # A fetch outside the map stops one machine after its first byte.
    bad = machine(root, "bad", args.memory, elf(print_byte(33) + mov(0x10000000)
                                                + bytes.fromhex("6100")), 2000)
    outputs, _ = run(args.host, root, bad, b, status=1)
    assert outputs[0][0] == b"!" and outputs[0][1] < 2000
    assert outputs[1] == expected[1]
    print("RH850 consoles and clocks match with and without skips, after early exit and failure")


def refusals(args, root):
    group = machine(root, "refused", args.memory, timer_program(65, 67), 1000)
    config = group[group.index("-d") + 1]
    for setting in ("SERIAL_FILE_PATH files", "DEVICE_CONFIG_SERIAL_FILFO_BASE_ADDR 0x1000",
                    "DEVICE_CONFIG_SERIAL_CH1_SERVER_PORTNO 12345"):
        config.write_text(setting + "\n")
        result = subprocess.run([args.host, *group], cwd=root, capture_output=True, timeout=10)
        assert result.returncode == 1 and b"unavailable for multiple machines" in result.stderr, result
    config.write_text("DEVICE_CONFIG_TIMER_FD 0\n")
    result = subprocess.run([args.host, *group], cwd=root, capture_output=True, timeout=10)
    assert result.returncode == 1 and b"must be positive" in result.stderr, result


def mixed(args, root):
    hello = args.stm32 / "test" / "hello"
    config = root / "stm32.cfg"
    board = args.device / "boards" / "pixhawk4" / "pixhawk4.dtb"
    config.write_text((hello / "device_config.txt").read_text() + f"DEVICE_CONFIG_DEVICE_TREE {board}\n")
    stm = ["--machine", "--cpu", args.stm32_module, "-c1", "-m", hello / "memory.txt",
           "-d", config, "-t216000", "--console-log", root / "stm32.out",
           "--log", root / "stm32.log", hello / "hello.elf"]
    rh = machine(root, "rh850", args.memory, timer_program(65, 1003), 100000, divider=7)
    expected = [run(args.host, root, group)[0][0] for group in (rh, stm)]
    assert expected[0][0].startswith(b"ABBB") and expected[0][1] == 100000, expected
    assert b"Hello, Athrill STM32!" in expected[1][0], expected
    options = ["--max-delay-usec", "10"]
    if args.time_check:
        options.extend(["--time", args.time_check])
    for iteration in range(10):
        outputs, errors = run(args.host, root, rh, stm, options=options)
        assert outputs == expected, (iteration, outputs, expected)
        if args.time_check:
            checks = re.findall(rb"TIMECHECK \d+ asks (\d+) late (\d+) lead (\d+)", errors)
            assert len(checks) == 2 and all(int(n) == 100 and int(late) == 0 and int(lead) <= 10000
                                           for n, late, lead in checks), errors
    print("10 shared-time runs matched the individual consoles and clocks")


def references(args, root):
    a = machine(root, "idle", args.memory, args.reference / "atk2-O0" / "atk2-sc1", 2000000)
    b = machine(root, "busy", args.memory, args.reference / "atk2-busy-O0" / "atk2-sc1", 3000000)
    expected = [run(args.host, root, group)[0][0] for group in (a, b)]
    assert all(b"Input Command:" in data for data, _ in expected), expected
    assert run(args.host, root, a, b)[0] == expected


def console(args, root):
    group = machine(root, "echo", args.memory, echo_program(), 100000)
    subprocess.run([args.endpoint, *group], cwd=root, check=True, timeout=10)
    group = machine(root, "terminal", args.memory, echo_program(), 100000000)
    group[1:1] = ["--console", "stdio"]
    output = group[group.index("--console-log") + 1]
    master, slave = os.openpty()
    try:
        with subprocess.Popen([args.host, *group], cwd=root, stdin=slave, stdout=subprocess.DEVNULL,
                              stderr=subprocess.PIPE) as process:
            try:
                deadline = time.monotonic() + 10
                while not output.exists() or not output.read_bytes():
                    assert process.poll() is None and time.monotonic() < deadline
                    time.sleep(0.01)
                os.write(master, b"Q")
                while output.read_bytes() != b">Q":
                    assert process.poll() is None and time.monotonic() < deadline
                    time.sleep(0.01)
            finally:
                process.terminate()
            assert process.wait(timeout=10) == 0
    finally:
        os.close(master)
        os.close(slave)


def process(args, root):
    group = machine(root, "process", args.memory, timer_program(65, 67), 1000)
    result = subprocess.run([args.host, *group[1:7], group[-1]], cwd=root, capture_output=True, timeout=10)
    assert result.returncode == 1 and b"EXIT for timeout(" in result.stdout, result
    assert result.stderr.endswith(b"ABBBBBBBBBBBBBB"), result


def lifetime(args, root):
    """The JIT of a machine lives as long as the machine: once and again, through a reset, and beside another machine."""
    groups = []
    # A loop of 100 rounds, then a jump out of the memory map
    fault = elf(mov(100, 6) + struct.pack("<HH", (6 << 11) | (0x12 << 5) | 31, 0xfd80 | (7 << 4) | 10)
                + mov(0x10000000) + bytes.fromhex("6100"))
    for name, program, clocks, jit, divider in (
            ("off", counting_program(1003), 30000, 0, 1), ("on", counting_program(1003), 30000, 1, 1),
            ("long", counting_program(9001), 20000000, 1, 1), ("invalid", counting_program(1003), 30000, 1, 0),
            ("fault", fault, 30000, 1, 1)):
        group = machine(root, name, args.memory, program, clocks, divider)
        config = group[group.index("-d") + 1]
        config.write_text(config.read_text() + f"DEVICE_CONFIG_RH850_JIT {jit}\n")
        groups.append(group)
    subprocess.run([args.lifetime, *(word for group in groups for word in group)], cwd=root, check=True, timeout=100)


def batches(args, root):
    """The devices see the same clocks when many instructions run between two ticks, in the interpreter and in the JIT."""
    for period in (23, 67, 1003, 9001):
        group = machine(root, "batches", args.memory, counting_program(period), 3000000)
        config = group[group.index("-d") + 1]
        original = config.read_text()
        outputs = []
        for setting in ("MAX_BATCH_CLOCKS 1", "MAX_BATCH_CLOCKS 7", "MAX_BATCH_CLOCKS 8192", "MAX_BATCH_CLOCKS 8192\nJIT"):
            jit = "DEVICE_CONFIG_RH850_JIT 1\n" if setting.endswith("JIT") else ""
            config.write_text(original + "DEBUG_FUNC_" + setting.removesuffix("\nJIT") + "\n" + jit)
            result = subprocess.run([args.host, *group[1:7], group[-1]], cwd=root, capture_output=True, timeout=60)
            assert result.returncode == 1 and b"EXIT for timeout(" in result.stdout, result
            outputs.append(result.stderr)
        assert len(outputs[0]) > 500 and len(set(outputs[0])) > 16, (period, len(outputs[0]))
        assert all(output == outputs[0] for output in outputs), (period, [len(output) for output in outputs])
        print(f"period {period}: {len(outputs[0])} bytes, equal")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("host", type=Path)
    parser.add_argument("memory", type=Path)
    parser.add_argument("case", choices=["console", "pair", "refusals", "mixed", "references", "process", "batches",
                                        "lifetime"])
    for option in ("endpoint", "module", "stm32", "stm32-module", "device", "time-check", "reference", "lifetime"):
        parser.add_argument("--" + option, type=Path)
    args = parser.parse_args()
    cases = dict(console=console, pair=pair, refusals=refusals, mixed=mixed, references=references, process=process,
                 batches=batches, lifetime=lifetime)
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as directory:
        cases[args.case](args, Path(directory))
