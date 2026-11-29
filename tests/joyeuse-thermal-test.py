#!/usr/bin/env python3
"""Compile both Joyeuse DTBs and check the effective thermal cooling graph.

Usage: python3 tests/joyeuse-thermal-test.py /path/to/patched/linux
The kernel tree supplies upstream includes; Armada DTS files come from this repo.
Requires cpp, dtc and fdtget on PATH.
"""
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
KERNEL = pathlib.Path(sys.argv[1]).resolve()


def run(*args):
    return subprocess.check_output(args, text=True).strip()


with tempfile.TemporaryDirectory(prefix="joyeuse-thermal-") as tmp:
    for panel in ("tianma", "huaxing"):
        name = f"sm7125-xiaomi-joyeuse-{panel}"
        pre = pathlib.Path(tmp) / (name + ".dts")
        dtb = pathlib.Path(tmp) / (name + ".dtb")
        pre.write_text(run(
            "cpp", "-nostdinc", "-undef", "-D__DTS__", "-x", "assembler-with-cpp",
            "-I" + str(ROOT / "packages/kernel/dts"),
            "-I" + str(KERNEL / "arch/arm64/boot/dts/qcom"),
            "-I" + str(KERNEL / "include"),
            str(ROOT / "packages/kernel/dts" / (name + ".dts")),
        ))
        result = subprocess.run(
            ["dtc", "-I", "dts", "-O", "dtb", "-o", str(dtb), str(pre)],
            capture_output=True, text=True,
        )
        if result.returncode:
            raise RuntimeError(result.stderr)

        def cells(node, prop):
            return [int(x) for x in run("fdtget", "-t", "u", str(dtb), node, prop).split()]

        for zone in [f"cpu{i}-thermal" for i in range(10)] + ["gpuss0-thermal", "gpuss1-thermal"]:
            base = "/thermal-zones/" + zone
            assert cells(base + "/trips/trip-point0", "temperature") == [80000], zone
            assert cells(base + "/trips/trip-point0", "hysteresis") == [2000], zone
            children = run("fdtget", "-l", str(dtb), base + "/trips").split()
            critical = [n for n in children if run("fdtget", str(dtb), base + "/trips/" + n, "type") == "critical"]
            assert len(critical) == 1, zone
            assert cells(base + "/trips/" + critical[0], "temperature") == [110000], zone
            if zone.startswith("cpu"):
                assert cells(base + "/trips/trip-point1", "temperature") == [95000], zone

        base = "/thermal-zones/battery-thermal"
        assert cells(base, "polling-delay") == [1000]
        assert cells(base, "polling-delay-passive") == [1000]
        assert cells(base + "/trips/battery-alert", "temperature") == [46000]
        assert cells(base + "/trips/battery-alert", "hysteresis") == [2000]
        assert cells(base + "/cooling-maps/map0", "trip") == cells(base + "/trips/battery-alert", "phandle")
        assert cells(base, "thermal-sensors") == cells("/battery-thermal-sensor", "phandle")
        assert run("fdtget", str(dtb), "/battery-thermal-sensor", "compatible") == "generic-adc-thermal"
        adc = cells("/battery-thermal-sensor", "io-channels")
        assert adc == cells("/soc@0/spmi@c440000/pmic@0/qgauge@4800", "io-channels")[:2]
        mapping = cells(base + "/cooling-maps/map0", "cooling-device")
        devices = ["/cpus/cpu@0", "/cpus/cpu@600", "/soc@0/gpu@5000000"]
        assert len(mapping) == 9
        for offset, device in zip(range(0, 9, 3), devices):
            assert mapping[offset:offset + 3] == cells(device, "phandle") + [0xffffffff, 0xffffffff]
        print(name + ": thermal thresholds, battery ADC and CPU/GPU cooling maps OK")
