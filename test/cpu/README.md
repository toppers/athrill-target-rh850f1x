# RH850 differential test

The test runs the same initial machine state through single-step execution,
cached execution and batching. With sljit it also runs each case with the JIT,
including a repeat with compiled blocks and RAM mappings already in place.
It compares registers, PSW, PC, system and exception state, link address,
validity and count, memory, clocks, cycle counts, errors and steps.
Single-batch checks also compare the decoded instruction at exit. They
cover short budgets, linked blocks, direct RAM access, device accesses
and exceptions in warm blocks. Flag tests cover overwritten values,
carry through ANDI and a condition read by SETF.

The test also reads every input in `test/insn/cases.txt` into a shared
4 KiB code and data image. It compares the runners for one instruction
per row. The separate `rh850-insn` test checks the expected outputs.

From the target checkout, with sibling `athrill` and `sljit` checkouts, run

```sh
cmake -S . -B ../build-2 -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DATHRILL_ENABLE_MROS=OFF -DATHRILL_SLJIT_DIR=../sljit
cmake --build ../build-2 --target rh850-differential -j 6
ctest --test-dir ../build-2 -R '^rh850-differential$' --output-on-failure
test/cpu/mutation_check.sh
```

Use a fresh build directory without `ATHRILL_SLJIT_DIR` for the interpreter
and batch runners alone. The mutation script needs Python 3.9 or later and
Ninja. It builds a temporary copy and requires the test to reject every
fault individually.

The test supplies its own device configuration. For a guest, add
`DEVICE_CONFIG_RH850_JIT 1` to the device configuration and use single-core
background execution (`-c1`). The JIT is off by default.
