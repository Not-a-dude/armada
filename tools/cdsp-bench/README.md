# Joyeuse CDSP comparison

`bench_common.h` supplies the same scalar SAD and dot-product kernels to the
A76 executable and the Hexagon shared object. The test reports median A76
compute time, median CDSP RPC time, and median empty-RPC latency for each
kernel. It checks the output before reporting timings.

Build only through the `CDSP benchmark` GitHub Actions workflow. Download its
artifact, put `libarmada_bench_skel.so` under `dsp/cdsp/` in a writable
HexagonFS root, then run the ARM executable as a client of `hexagonrpcd -c`
with the Joyeuse CDSP shell. Joyeuse uses the Atoll context banks:
stream IDs `0x1401` through `0x1408`, each with mask `0x20`. The Talos
`0x1081` IDs are incorrect for this device.

The current benchmark is a scalar baseline. Enabling `-mhvx` does not prove
that the generated module uses HVX, and its timings must not be presented
as an HVX comparison.

Hexagon SDK 4.5.0.4 supplies Tools 8.5.08 and v66 libraries. The miatoll CDSP
firmware and unsigned shell both carry ELF flags `0x66`. Useful reference
examples under `HEXAGON_SDK_ROOT` are:

- `examples/calculator`: a small FastRPC interface, generated stub/skeleton,
  CDSP domain 3, and unsigned-PD selection.
- `examples/qhl_hvx`: HVX vector operations and FFT for v66/v68.
- `examples/hap_example`: power and compute-resource requests.
- `examples/asyncdspq_example/src/fcvqueuetest_imp.c`: an explicit
  `HAP_power_set_HVX` power vote.

The SDK walkthroughs build and deploy through ADB and link the host against
Qualcomm's `libadsprpc`. They are references for DSP code; their host binaries
have not been validated against the mainline FastRPC ioctl interface. Keep
the existing mainline `hexagonrpcd` path for the initial PD test. Build and
inspect DSP modules in CI before attempting execution on the phone.
