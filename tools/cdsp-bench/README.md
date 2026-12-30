# SM7125 Hexagon 692 CDSP and HVX 128B benchmark

`bench_common.h` supplies bit-exact reference implementations of `uint8` SAD,
`int16` dot product, and `int8` dot/MAC kernels to both the ARM64 Cortex-A76
runner (`bench_host.c`) and the freestanding Hexagon V66 + 128-byte HVX module
(`bench_dsp.c`).

## Architecture and runtime details

- Target ISA: Hexagon V66 (`0x66`) with 128-byte HVX SIMD
  (`-mcpu=hexagonv66 -mhvx=v66 -mhvx-length=128B`), compatible with SM7125
  Hexagon 692 (`2x1024-bit` / `2x128B` HVX) and forward-compatible with
  V68/V73/V75/V79 Hexagon CDSPs.
- Freestanding C shared object (`-ffreestanding -nostdlib -G0 -fshort-enums`):
  zero `NEEDED` dependency on `libc++.so.1` or `libc++abi.so.1`, avoiding
  `EF_HEXAGON_MACH` mismatches on V66 user-PD shells.
- Dynamic `HAP_power_set` + `qurt_hvx_lock(QURT_HVX_MODE_128B)` voting:
  resolved via weak symbols / `dlsym` from `fastrpc_shell_unsigned_3` without
  proprietary SDK headers, powering on HVX and voting DCVS TURBO/NOMINAL
  voltage corners and bus bandwidth before running compute kernels.
- Hardware telemetry: measures pure on-DSP kernel execution using Hexagon's
  19.2 MHz `c31:30` timer alongside end-to-end `CDSP+RPC` time, GOPS and GB/s
  throughput, and empty-RPC turnaround latency in interrupt vs FastRPC poll
  mode (`FASTRPC_POLL_MODE`).
- Host transport backends:
  1. `--libcdsprpc` (default when `libcdsprpc.so` is installed and
     `HEXAGONRPC_FD` is unset): opens an unsigned CDSP session via
     `libcdsprpc.so`, allocates zero-copy `rpcmem_alloc` buffers, and toggles
     `RPC_POLL_QOS`.
  2. `--direct` (`-d /dev/fastrpc-cdsp`): talks directly to `/dev/fastrpc-cdsp`
     using kernel FastRPC ioctls (`FASTRPC_IOCTL_INIT_CREATE`,
     `FASTRPC_IOCTL_ALLOC_DMA_BUFF`, `FASTRPC_IOCTL_MEM_MAP`,
     `FASTRPC_IOCTL_SET_OPTION`) with an internal user-PD reverse-RPC listener.
  3. `--hexagonrpc` (automatic when `HEXAGONRPC_FD` is set): runs as a client
     of `hexagonrpcd -u -c fastrpc_shell_unsigned_3`.

## Building and running

Build through the `CDSP benchmark` GitHub Actions workflow. Place
`libarmada_bench_skel.so` in the DSP search path (for example `./` with
`DSP_LIBRARY_PATH=$PWD` under `libcdsprpc.so`, `--dsp-dir $PWD` in `--direct`
mode, or `dsp/cdsp/` in a `hexagonrpcd` root), then run `./armada-cdsp-bench`.

SM7125 (Joyeuse and Curtana) uses Atoll CDSP context banks `0x1401` through
`0x1408` with mask `0x20` and a `0x80000000-0xf7ffffff` IOVA ceiling.

Link `libarmada_bench_skel.so` with `hexagon_skel.ld`, `--hash-style=sysv`,
`-Bsymbolic`, `-z max-page-size=4096`, and `-fno-stack-protector` so the ELF
and program headers sit in the first 4 KiB `PT_LOAD` segment (`off == va`).
If an earlier failed unsigned spawn leaks a SID bit in QuRT, cycle
`stop`/`start` on `/sys/class/remoteproc/remoteproc1/state` before retrying.
