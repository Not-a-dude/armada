#!/usr/bin/env python3
import importlib.machinery
import importlib.util
import math
import os
import sys
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
DAEMON_PATH = REPO_ROOT / "system_files" / "usr" / "libexec" / "armada" / "armada-touchd"
PLUGIN_PY_MODULES = REPO_ROOT / "decky" / "armada-touch" / "py_modules"


def load_touchd_module():
    loader = importlib.machinery.SourceFileLoader("armada_touchd", str(DAEMON_PATH))
    spec = importlib.util.spec_from_loader("armada_touchd", loader)
    assert spec is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules["armada_touchd"] = module
    loader.exec_module(module)
    return module


touchd = load_touchd_module()
sys.path.insert(0, str(PLUGIN_PY_MODULES))
import armada_touch  # noqa: E402


def landscape_to_raw_90(px: float, py: float, screen_w: int = 2400, screen_h: int = 1080) -> tuple[int, int]:
    # Inverse of 90-degree RIGHT_UP transform: lx = ry, ly = 1 - rx.
    lx = px / float(screen_w - 1)
    ly = py / float(screen_h - 1)
    rx = 1.0 - ly
    ry = lx
    return (int(round(rx * 1079.0)), int(round(ry * 2399.0)))


class RecordingHapticsBackend:
    name = "Mock LRA Backend"

    def __init__(self) -> None:
        self.calls: list[tuple[float, int]] = []

    def set_amplitude(self, amplitude: float, duration_ms: int) -> None:
        self.calls.append((round(amplitude, 4), int(duration_ms)))

    def close(self) -> None:
        self.set_amplitude(0.0, 0)


class MockGyroBackend:
    name = "Mock SSC Gyro"

    def __init__(self) -> None:
        self.samples: list[tuple[float, float, float]] = []

    def poll_sample(self):
        return self.samples.pop(0) if self.samples else None

    def close(self) -> None:
        pass


class ArmadaTouchDaemonTests(unittest.TestCase):
    def test_rotation_resolution_and_portrait_to_landscape_mapping(self) -> None:
        self.assertEqual(touchd.resolve_rotation_deg("auto", "right", 1080, 2400, 2400, 1080), 90)
        self.assertEqual(touchd.resolve_rotation_deg("auto", "Left Side Up", 1080, 2400, 2400, 1080), 270)
        self.assertEqual(touchd.resolve_rotation_deg("auto", "upside-down", 1080, 2400, 2400, 1080), 180)
        self.assertEqual(touchd.resolve_rotation_deg("auto", "", 1080, 2400, 2400, 1080), 90)
        self.assertEqual(touchd.resolve_rotation_deg("270", "right", 1080, 2400, 2400, 1080), 270)

        # 90 deg (RIGHT_UP): portrait top-right (1079, 0) -> landscape top-left (0, 0).
        self.assertEqual(
            touchd.transform_touch_point(1079, 0, 0, 1079, 0, 2399, 2400, 1080, 90),
            (0.0, 0.0),
        )
        # Portrait bottom-left (0, 2399) -> landscape bottom-right (2399, 1079).
        self.assertEqual(
            touchd.transform_touch_point(0, 2399, 0, 1079, 0, 2399, 2400, 1080, 90),
            (2399.0, 1079.0),
        )
        # 270 deg (LEFT_UP): portrait bottom-left (0, 2399) -> landscape top-left (0, 0).
        self.assertEqual(
            touchd.transform_touch_point(0, 2399, 0, 1079, 0, 2399, 2400, 1080, 270),
            (0.0, 0.0),
        )

    def test_layout_presets_and_aligned_overlay_geometry(self) -> None:
        for preset in touchd.PRESETS:
            controls = touchd.build_layout(2400, 1080, preset, 100)
            ids = {c.id for c in controls}
            self.assertTrue({"dpad", "face_a", "face_b", "face_x", "face_y", "steam", "qam"}.issubset(ids))
            if preset == "arcade":
                self.assertNotIn("left_stick", ids)
                self.assertNotIn("right_stick", ids)
            else:
                self.assertIn("left_stick", ids)
                self.assertIn("right_stick", ids)

            wx, wy, ww, wh = touchd.layout_window_geometry(controls, 2400, 1080)
            self.assertEqual(wx % 8, 0)
            self.assertEqual(wy % 8, 0)
            self.assertEqual(ww % 8, 0)
            self.assertEqual(wh % 8, 0)
            self.assertLessEqual(wx + ww, 2400)
            self.assertLessEqual(wy + wh, 1080)
            if preset in ("standard", "compact", "arcade"):
                # Top MangoHud strip stays outside the partial overlay bounding box.
                self.assertGreaterEqual(wy, 120)

    def test_stick_deadzone_clamping_and_dpad_sectors(self) -> None:
        vx, vy, _ = touchd.compute_stick_vector(4.0, 3.0, 100.0, deadzone=0.08)
        self.assertEqual((vx, vy), (0.0, 0.0))

        vx, vy, norm = touchd.compute_stick_vector(150.0, 150.0, 100.0, deadzone=0.08)
        self.assertGreater(norm, 1.4)
        self.assertAlmostEqual(math.hypot(vx, vy), 1.0, places=5)

        self.assertEqual(touchd.compute_dpad_hat(0.0, 0.0, 100.0), (0, 0))
        self.assertEqual(touchd.compute_dpad_hat(80.0, 0.0, 100.0), (1, 0))
        self.assertEqual(touchd.compute_dpad_hat(-80.0, 0.0, 100.0), (-1, 0))
        self.assertEqual(touchd.compute_dpad_hat(0.0, -80.0, 100.0), (0, -1))
        self.assertEqual(touchd.compute_dpad_hat(65.0, 65.0, 100.0), (1, 1))

    def test_multitouch_slots_chords_and_zero_stationary_dirty_commits(self) -> None:
        proc = touchd.MultiTouchProcessor(
            screen_w=2400,
            screen_h=1080,
            rotation_deg=90,
            preset="standard",
            scale_pct=100,
            left_stick_floating=True,
        )
        # Clear initial full-redraw flag.
        self.assertTrue(len(proc.collect_dirty_controls()) > 0)
        self.assertEqual(proc.collect_dirty_controls(), set())

        ls = proc.control_map["left_stick"]
        rs = proc.control_map["right_stick"]
        r2 = proc.control_map["r2"]
        btn_a = proc.control_map["face_a"]
        btn_b = proc.control_map["face_b"]

        # Slot 0 lands on Left Stick, Slot 1 on Right Stick, Slot 2 on R2, Slot 3 between A and B (thumb chord).
        ls_raw0 = landscape_to_raw_90(ls.cx, ls.cy)
        rs_raw0 = landscape_to_raw_90(rs.cx + rs.rx * 0.5, rs.cy)
        r2_raw = landscape_to_raw_90(r2.cx, r2.cy)
        chord_raw = landscape_to_raw_90((btn_a.cx + btn_b.cx) * 0.5, (btn_a.cy + btn_b.cy) * 0.5)

        events = [
            (touchd.EV_ABS, touchd.ABS_MT_SLOT, 0),
            (touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, 100),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_X, ls_raw0[0]),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, ls_raw0[1]),
            (touchd.EV_ABS, touchd.ABS_MT_SLOT, 1),
            (touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, 101),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_X, rs_raw0[0]),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, rs_raw0[1]),
            (touchd.EV_ABS, touchd.ABS_MT_SLOT, 2),
            (touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, 102),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_X, r2_raw[0]),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, r2_raw[1]),
            (touchd.EV_ABS, touchd.ABS_MT_SLOT, 3),
            (touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, 103),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_X, chord_raw[0]),
            (touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, chord_raw[1]),
            (touchd.EV_SYN, touchd.SYN_REPORT, 0),
        ]
        pulses: list[str] = []
        for ev_t, ev_c, ev_v in events:
            pulses.extend(proc.process_event(ev_t, ev_c, ev_v, now=10.0))

        self.assertIn("button", pulses)
        self.assertTrue(proc.frame.right_stick_touched)
        self.assertGreater(proc.frame.rx, 0.35)
        self.assertEqual(proc.frame.r2, 255)
        self.assertIn(touchd.BTN_SOUTH, proc.frame.buttons)
        self.assertIn(touchd.BTN_EAST, proc.frame.buttons)

        dirty = proc.collect_dirty_controls()
        self.assertTrue({"left_stick", "right_stick", "r2", "face_a", "face_b"}.issubset(dirty))

        # Stationary held fingers emit zero dirty controls (0.0 ms cached partial overlay reuse).
        proc.process_event(touchd.EV_SYN, touchd.SYN_REPORT, 0, now=10.016)
        self.assertEqual(proc.collect_dirty_controls(), set())

        # Drag slot 0 to full right rim of Left Stick and verify edge haptic pulse + dirty rect only for left_stick.
        ls_rim = landscape_to_raw_90(ls.cx + ls.rx * 1.05, ls.cy)
        proc.process_event(touchd.EV_ABS, touchd.ABS_MT_SLOT, 0, now=10.20)
        proc.process_event(touchd.EV_ABS, touchd.ABS_MT_POSITION_X, ls_rim[0], now=10.20)
        proc.process_event(touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, ls_rim[1], now=10.20)
        rim_pulses = proc.process_event(touchd.EV_SYN, touchd.SYN_REPORT, 0, now=10.20)
        self.assertIn("edge", rim_pulses)
        self.assertAlmostEqual(proc.frame.lx, 1.0, places=2)
        self.assertEqual(proc.collect_dirty_controls(), {"left_stick"})

        # Three-finger quick tap toggles quick_hidden cleanly.
        proc.reset_touches()
        for slot_idx, x_pos in enumerate((700.0, 900.0, 1100.0)):
            rx, ry = landscape_to_raw_90(x_pos, 400.0)
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_SLOT, slot_idx, now=20.0)
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, 200 + slot_idx, now=20.0)
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_POSITION_X, rx, now=20.0)
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_POSITION_Y, ry, now=20.0)
        proc.process_event(touchd.EV_SYN, touchd.SYN_REPORT, 0, now=20.0)
        for slot_idx in range(3):
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_SLOT, slot_idx, now=20.08)
            proc.process_event(touchd.EV_ABS, touchd.ABS_MT_TRACKING_ID, -1, now=20.08)
        proc.process_event(touchd.EV_SYN, touchd.SYN_REPORT, 0, now=20.08)
        self.assertTrue(proc.quick_hidden)

    def test_gyro_calibration_axis_mapping_stick_and_mouse_outputs(self) -> None:
        cfg = touchd.default_config(True)
        gyro = touchd.GyroProcessor()

        # Shake during calibration is rejected calmly.
        gyro.start_calibration(now=0.0, duration_sec=1.5)
        for i in range(10):
            val = 0.6 if i % 2 == 0 else -0.6
            gyro.feed_sample(val, 0.0, 0.0, i * 0.2, 0.005, cfg, 90, False, 0)
        self.assertFalse(gyro.calibrated)
        self.assertIn("moved", gyro.last_calibration_error)

        # Still calibration captures drift bias accurately.
        gyro.start_calibration(now=10.0, duration_sec=1.5)
        saved_flag = False
        for i in range(12):
            _, _, _, _, done = gyro.feed_sample(0.03, -0.02, 0.01, 10.0 + (i + 1) * 0.15, 0.005, cfg, 90, False, 0)
            saved_flag = saved_flag or done
        self.assertTrue(saved_flag)
        self.assertTrue(gyro.calibrated)
        self.assertAlmostEqual(gyro.bias[0], 0.03, places=4)
        self.assertAlmostEqual(gyro.bias[1], -0.02, places=4)

        # Inactive when right stick is untouched in right_stick_touch mode.
        sx, sy, mx, my, _ = gyro.feed_sample(-0.8, 0.4, 0.01, 12.0, 0.005, cfg, 90, right_stick_touched=False, l2_value=0)
        self.assertEqual((sx, sy, mx, my), (0.0, 0.0, 0, 0))

        # Active when right stick is touched: 90 deg maps -gx -> +aim_x (turn right) and +gy -> +aim_y (look down).
        sx, sy, _, _, _ = gyro.feed_sample(-0.77, 0.38, 0.01, 12.01, 0.005, cfg, 90, right_stick_touched=True, l2_value=0)
        self.assertGreater(sx, 0.15)
        self.assertGreater(sy, 0.08)

        # Anti-deadzone lifts small gyro input past typical 12% game stick deadzones.
        out_rx, out_ry = touchd.GyroProcessor.combine_right_stick(0.0, 0.0, 0.02, 0.0)
        self.assertGreaterEqual(out_rx, int(0.12 * 32767))
        self.assertEqual(out_ry, 0)

        # Mouse Aim mode accumulates sub-pixel motion without losing slow micro-aiming.
        mouse_cfg = {**cfg, "gyro_mode": "l2_aim", "gyro_output": "mouse", "gyro_sensitivity": 100}
        total_dx = 0
        for step in range(10):
            _, _, dx, _, _ = gyro.feed_sample(-0.18, -0.02, 0.01, 13.0 + step * 0.005, 0.005, mouse_cfg, 90, False, l2_value=255)
            total_dx += dx
        self.assertGreater(total_dx, 4)

    def test_haptics_pulse_and_ff_rumble_mixing(self) -> None:
        hw = RecordingHapticsBackend()
        hap = touchd.HapticsProcessor(hw)

        # Medium button pulse activates motor and stops cleanly once pulse expires.
        amp = hap.trigger_pulse("button", "medium", now=1.0)
        self.assertAlmostEqual(amp, 0.68, places=2)
        self.assertGreater(hw.calls[-1][0], 0.65)
        hap.sync(now=1.05, game_rumble_enabled=True)
        self.assertEqual(hw.calls[-1][0], 0.0)

        # Explicit test pulse still fires even when button feel is set to "off".
        test_amp = hap.trigger_pulse("test", "off", now=2.0)
        self.assertGreaterEqual(test_amp, 0.55)
        hap.sync(now=2.2, game_rumble_enabled=True)

        # Game FF_RUMBLE mixes strong and weak motors scaled by FF_GAIN.
        hap.set_gain(32768)
        hap.upload_effect(effect_id=3, effect_type=touchd.FF_RUMBLE, strong=65535, weak=32768, periodic_mag=0, length_ms=250, delay_ms=0)
        hap.play_effect(effect_id=3, repeat_count=1, now=3.0, game_rumble_enabled=True)
        self.assertGreater(hw.calls[-1][0], 0.40)
        hap.sync(now=3.30, game_rumble_enabled=True)
        self.assertEqual(hw.calls[-1][0], 0.0)

    def test_config_persistence_ipc_and_decky_client_offline_fallback(self) -> None:
        self.assertTrue(touchd.default_enabled_for_device({"ARMADA_IP_TARGETS": ""}))
        self.assertFalse(touchd.default_enabled_for_device({"ARMADA_IP_TARGETS": "deck-uhid,xb360"}))

        with tempfile.TemporaryDirectory() as tmp:
            cfg_file = Path(tmp) / "config.json"
            sock_file = Path(tmp) / "armada-touch.sock"

            daemon = touchd.TouchDaemon(cfg_path=cfg_file, sock_path=sock_file)
            daemon.haptics_backend = RecordingHapticsBackend()
            daemon.haptics.backend = daemon.haptics_backend
            daemon.gyro_backend = MockGyroBackend()

            res = daemon.handle_ipc_request({"cmd": "get_state"}, now=5.0)
            self.assertTrue(res["ok"])
            self.assertTrue(res["status"]["gyro_supported"])
            self.assertTrue(res["status"]["haptics_supported"])

            patched = daemon.handle_ipc_request(
                {"cmd": "patch_config", "changes": {"preset": "shooter", "opacity": 120, "gyro_sensitivity": 165}},
                now=5.1,
            )
            self.assertTrue(patched["ok"])
            self.assertEqual(patched["config"]["preset"], "shooter")
            self.assertEqual(patched["config"]["opacity"], 95)
            self.assertEqual(patched["config"]["gyro_sensitivity"], 165)

            reloaded = touchd.load_config(cfg_file)
            self.assertEqual(reloaded["preset"], "shooter")
            self.assertEqual(reloaded["opacity"], 95)

            vib = daemon.handle_ipc_request({"cmd": "test_vibration"}, now=5.2)
            self.assertTrue(vib["ok"])
            self.assertTrue(vib["triggered"])

            cal = daemon.handle_ipc_request({"cmd": "calibrate_gyro"}, now=5.3)
            self.assertTrue(cal["ok"])
            self.assertTrue(cal["status"]["gyro_calibrating"])

            # Verify Decky Python client offline fallback writes & normalizes config when socket is absent.
            old_cfg_env = os.environ.get("ARMADA_TOUCH_CONFIG")
            old_sock_env = os.environ.get("ARMADA_TOUCH_SOCKET")
            try:
                os.environ["ARMADA_TOUCH_CONFIG"] = str(cfg_file)
                os.environ["ARMADA_TOUCH_SOCKET"] = str(sock_file)
                offline_state = armada_touch.get_state()
                self.assertFalse(offline_state["status"]["running"])
                self.assertEqual(offline_state["config"]["preset"], "shooter")
                updated_offline = armada_touch.patch_config({"preset": "compact", "scale": 115})
                self.assertEqual(updated_offline["config"]["preset"], "compact")
                self.assertEqual(touchd.load_config(cfg_file)["scale"], 115)
            finally:
                if old_cfg_env is None:
                    os.environ.pop("ARMADA_TOUCH_CONFIG", None)
                else:
                    os.environ["ARMADA_TOUCH_CONFIG"] = old_cfg_env
                if old_sock_env is None:
                    os.environ.pop("ARMADA_TOUCH_SOCKET", None)
                else:
                    os.environ["ARMADA_TOUCH_SOCKET"] = old_sock_env

    def test_software_argb32_renderer_and_dirty_clip(self) -> None:
        import ctypes

        controls = touchd.build_layout(1280, 720, "shooter", 100)
        wx, wy, ww, wh = touchd.layout_window_geometry(controls, 1280, 720)
        buf = (ctypes.c_uint32 * (ww * wh))()
        renderer = touchd.SoftwareSurfaceRenderer()
        frame = touchd.GamepadFrame(pressed_ids={"face_a"})
        renderer.draw(buf, wx, wy, ww, wh, controls, frame, opacity_pct=65, clip_rect=None)

        btn_a = next(c for c in controls if c.id == "face_a")
        ax = int(round(btn_a.cx - wx))
        ay = int(round(btn_a.cy - wy))
        center_px = buf[ay * ww + ax]
        self.assertGreater((center_px >> 24) & 0xFF, 80)
        # Center of screen between sticks stays completely transparent (0x00000000).
        mid_x = int(1280 * 0.5 - wx)
        mid_y = int(720 * 0.45 - wy)
        self.assertEqual(buf[mid_y * ww + mid_x], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
