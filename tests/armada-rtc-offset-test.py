#!/usr/bin/python3
import importlib.machinery
import importlib.util
import os
import tempfile
import unittest

SCRIPT = os.path.join(
    os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
    "system_files/usr/libexec/armada/armada-rtc-offset",
)

loader = importlib.machinery.SourceFileLoader("armada_rtc_offset", SCRIPT)
spec = importlib.util.spec_from_loader(loader.name, loader)
mod = importlib.util.module_from_spec(spec)
loader.exec_module(mod)


class RtcOffsetTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.rtc = os.path.join(self.tmp.name, "since_epoch")
        self.state = os.path.join(self.tmp.name, "rtc-offset")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, path, value):
        with open(path, "w", encoding="ascii") as f:
            f.write(f"{value}\n")

    def test_save_and_restore_raw_rtc(self):
        # Raw PMIC RTC at 6 days, NTP-synced wall clock in 2026.
        self.write(self.rtc, 502055)
        saved = mod.save(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1797933877.4,
            synced_fn=lambda: True,
        )
        self.assertTrue(saved)
        self.assertEqual(mod.read_offset(self.state), 1797933877 - 502055)

        # Next boot: RTC advanced by 3600s, system clock fell back to Oct 2026.
        self.write(self.rtc, 505655)
        applied = []
        restored = mod.restore(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1792281600.0,
            settime_fn=applied.append,
        )
        self.assertTrue(restored)
        self.assertEqual(applied, [float(1797933877 + 3600)])

    def test_save_skips_when_unsynced(self):
        self.write(self.rtc, 502055)
        saved = mod.save(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1797933877.0,
            synced_fn=lambda: False,
        )
        self.assertFalse(saved)
        self.assertFalse(os.path.exists(self.state))

    def test_save_skips_when_rtc_has_wall_time(self):
        self.write(self.rtc, 1797933877)
        saved = mod.save(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1797933877.0,
            synced_fn=lambda: True,
        )
        self.assertFalse(saved)
        self.assertFalse(os.path.exists(self.state))

    def test_save_skips_small_drift(self):
        self.write(self.rtc, 502055)
        self.write(self.state, 1797933877 - 502055)
        saved = mod.save(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1797933878.0,
            synced_fn=lambda: True,
        )
        self.assertFalse(saved)

    def test_restore_skips_when_rtc_has_wall_time(self):
        self.write(self.rtc, 1797933877)
        self.write(self.state, 1797431822)
        applied = []
        restored = mod.restore(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1792281600.0,
            settime_fn=applied.append,
        )
        self.assertFalse(restored)
        self.assertEqual(applied, [])

    def test_restore_never_moves_clock_backwards(self):
        self.write(self.rtc, 502055)
        self.write(self.state, 1797431822)
        applied = []
        restored = mod.restore(
            rtc_path=self.rtc,
            state_path=self.state,
            now_fn=lambda: 1797933877.0 + 10.0,
            settime_fn=applied.append,
        )
        self.assertFalse(restored)
        self.assertEqual(applied, [])

    def test_restore_skips_missing_state_or_rtc(self):
        applied = []
        self.assertFalse(
            mod.restore(
                rtc_path=self.rtc,
                state_path=self.state,
                now_fn=lambda: 1792281600.0,
                settime_fn=applied.append,
            )
        )
        self.write(self.rtc, 502055)
        self.assertFalse(
            mod.restore(
                rtc_path=self.rtc,
                state_path=self.state,
                now_fn=lambda: 1792281600.0,
                settime_fn=applied.append,
            )
        )
        self.assertEqual(applied, [])


if __name__ == "__main__":
    unittest.main()
