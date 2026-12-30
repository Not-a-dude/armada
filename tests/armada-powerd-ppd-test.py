import importlib.machinery
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

try:
    import gi

    gi.require_version("Gio", "2.0")
    from gi.repository import Gio, GLib
except (ImportError, ValueError):
    Gio = GLib = None


ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "system_files/usr/lib/armada"))

loader = importlib.machinery.SourceFileLoader(
    "armada_powerd", str(ROOT / "system_files/usr/libexec/armada/armada-powerd")
)
spec = importlib.util.spec_from_loader(loader.name, loader)
powerd = importlib.util.module_from_spec(spec)
loader.exec_module(powerd)
powerd.GLib = GLib
powerd.Gio = Gio


class FakeConnection:
    def __init__(self):
        self.signals = []

    def emit_signal(self, _dest, path, iface, name, params):
        self.signals.append((path, iface, name, params.unpack()))

    def ppd_changes(self, prop):
        return [
            args[1][prop]
            for path, _iface, name, args in self.signals
            if path == powerd.PPD_PATH and name == "PropertiesChanged" and prop in args[1]
        ]

    def released(self):
        return [args[0] for _path, _iface, name, args in self.signals if name == "ProfileReleased"]


@unittest.skipUnless(GLib, "needs PyGObject (python3-gobject)")
class PowerProfilesTest(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.state = Path(work.name) / "powerd.state"
        self.enterContext(patch.object(powerd, "STATE_FILE", self.state))
        self.watches = []
        self.unwatched = []
        self.enterContext(patch.object(Gio, "bus_watch_name_on_connection", self.watch))
        self.enterContext(patch.object(Gio, "bus_unwatch_name", self.unwatched.append))
        daemon = powerd.ArmadaPower.__new__(powerd.ArmadaPower)
        daemon.profile = "balanced"
        daemon.default_profile = "balanced"
        daemon.profile_labels = {"eco": "Battery Saver", "balanced": "Balanced", "performance": "Max"}
        daemon.gpu_level = "auto"
        daemon.manual_gpu_clock = 0
        daemon.mode = "game"
        daemon.mode_profiles = {"game": "balanced", "desktop": "balanced"}
        daemon.holds = {}
        daemon.next_cookie = 1
        daemon.hold_watches = {}
        daemon.connection = FakeConnection()
        self.applied = []
        daemon.apply_profile = lambda: self.applied.append(daemon.profile)
        self.daemon = daemon

    def watch(self, _connection, name, _flags, _appeared, vanished):
        self.watches.append((name, vanished))
        return len(self.watches)

    def saved(self):
        return dict(line.split("=", 1) for line in self.state.read_text().splitlines())

    def saved_profile(self):
        return self.saved()["profile"]

    def enter(self, mode):
        self.daemon.session_mode = lambda: mode
        self.daemon.refresh_mode()

    def test_profiles_use_power_profiles_daemon_names(self):
        profiles = self.daemon.ppd_get_property("Profiles").unpack()
        self.assertEqual([p["Profile"] for p in profiles], ["power-saver", "balanced", "performance"])
        self.assertTrue(all(p["Driver"] != "placeholder" for p in profiles))
        self.assertEqual(self.daemon.ppd_get_property("ActiveProfile").unpack(), "balanced")
        self.assertEqual(self.daemon.ppd_get_property("PerformanceDegraded").unpack(), "")
        self.daemon.profile = "eco"
        self.assertEqual(self.daemon.ppd_get_property("ActiveProfile").unpack(), "power-saver")

    def test_plasma_switch_applies_the_armada_profile_and_notifies_every_interface(self):
        ok = self.daemon.handle_ppd_set_property(None, ":1.5", powerd.PPD_PATH, powerd.PPD_NAME,
                                                 "ActiveProfile", GLib.Variant("s", "power-saver"))
        self.assertTrue(ok)
        self.assertEqual((self.daemon.profile, self.applied, self.saved_profile()), ("eco", ["eco"], "eco"))
        self.assertEqual(self.daemon.connection.ppd_changes("ActiveProfile"), ["power-saver"])
        steam = [args[1] for path, _i, _n, args in self.daemon.connection.signals
                 if path == powerd.OBJECT_PATH and args[0] == powerd.IFACE_PROFILE]
        self.assertEqual(steam, [{"PerformanceProfile": "Battery Saver"}])

    def test_plasma_switch_does_not_depend_on_profile_labels(self):
        self.daemon.profile_labels = {"eco": "Same", "balanced": "Same", "performance": "Same"}
        self.daemon.handle_ppd_set_property(None, ":1.5", powerd.PPD_PATH, powerd.PPD_NAME,
                                            "ActiveProfile", GLib.Variant("s", "performance"))
        self.assertEqual((self.daemon.profile, self.saved_profile()), ("performance", "performance"))

    def test_unknown_plasma_profile_is_rejected(self):
        ok = self.daemon.handle_ppd_set_property(None, ":1.5", powerd.PPD_PATH, powerd.PPD_NAME,
                                                 "ActiveProfile", GLib.Variant("s", "eco"))
        self.assertFalse(ok)
        self.assertEqual((self.daemon.profile, self.applied), ("balanced", []))

    def test_steam_switch_reaches_plasma(self):
        self.daemon.set_property("Profile", GLib.Variant("s", "Max"))
        self.assertEqual(self.daemon.connection.ppd_changes("ActiveProfile"), ["performance"])

    def test_holds_apply_restore_and_are_not_saved(self):
        first = self.daemon.hold_profile("performance", "game", "app", ":1.9")
        self.assertEqual((self.daemon.profile, self.saved_profile()), ("performance", "balanced"))
        second = self.daemon.hold_profile("power-saver", "battery", "app", ":1.9")
        self.assertEqual(self.daemon.profile, "eco")
        self.assertEqual(len(self.watches), 1)
        self.daemon.release_hold(second)
        self.assertEqual(self.daemon.profile, "performance")
        self.daemon.release_hold(first)
        self.assertEqual((self.daemon.profile, self.saved_profile()), ("balanced", "balanced"))
        self.assertEqual(self.daemon.connection.released(), [second, first])
        self.assertEqual(self.unwatched, [1])
        self.assertEqual(self.daemon.connection.ppd_changes("ActiveProfileHolds")[-1], [])
        with self.assertRaises(ValueError):
            self.daemon.hold_profile("balanced", "", "", ":1.9")
        with self.assertRaises(KeyError):
            self.daemon.release_hold(first)

    def test_user_switch_drops_holds(self):
        cookie = self.daemon.hold_profile("performance", "game", "app", ":1.9")
        self.daemon.set_property("Profile", GLib.Variant("s", "Battery Saver"))
        self.assertEqual((self.daemon.profile, self.daemon.holds), ("eco", {}))
        self.assertEqual(self.daemon.connection.released(), [cookie])
        self.assertEqual(self.saved_profile(), "eco")
        self.assertEqual(self.unwatched, [1])

    def test_holder_leaving_the_bus_releases_its_holds(self):
        self.daemon.hold_profile("performance", "game", "app", ":1.9")
        other = self.daemon.hold_profile("performance", "game", "other", ":1.10")
        name, vanished = self.watches[0]
        vanished(None, name)
        self.assertEqual(list(self.daemon.holds), [other])
        self.assertEqual(self.daemon.profile, "performance")

    def test_desktop_and_game_mode_keep_their_own_selection(self):
        self.enter("desktop")
        self.assertEqual(self.applied, [])
        self.daemon.handle_ppd_set_property(None, ":1.5", powerd.PPD_PATH, powerd.PPD_NAME,
                                            "ActiveProfile", GLib.Variant("s", "performance"))
        self.assertEqual(self.saved(), {"profile": "balanced", "desktop_profile": "performance",
                                        "gpu_level": "auto", "manual_gpu_clock": "0"})
        self.enter("game")
        self.assertEqual((self.daemon.profile, self.applied), ("balanced", ["performance", "balanced"]))
        self.assertEqual(self.daemon.connection.ppd_changes("ActiveProfile"), ["performance", "balanced"])
        self.daemon.set_property("Profile", GLib.Variant("s", "Battery Saver"))
        self.enter("desktop")
        self.assertEqual(self.daemon.profile, "performance")
        self.assertEqual(self.daemon.mode_profiles, {"game": "eco", "desktop": "performance"})

    def test_unknown_session_keeps_the_current_mode(self):
        self.enter("desktop")
        self.enter(None)
        self.assertEqual(self.daemon.mode, "desktop")

    def test_mode_change_drops_holds_and_state_loads_both_profiles(self):
        cookie = self.daemon.hold_profile("performance", "game", "app", ":1.9")
        self.enter("desktop")
        self.assertEqual((self.daemon.holds, self.daemon.profile), ({}, "balanced"))
        self.assertIn(cookie, self.daemon.connection.released())
        self.state.write_text("profile=eco\ndesktop_profile=performance\n")
        self.daemon.load_state()
        self.assertEqual(self.daemon.mode_profiles, {"game": "eco", "desktop": "performance"})

    def test_session_desktop_decides_the_mode(self):
        session = "/org/freedesktop/login1/session/_376"
        answers = {
            (powerd.LOGIN1_SEAT_PATH, "ActiveSession"): ("76", session),
            (session, "Class"): "user",
            (session, "Type"): "wayland",
            (session, "Desktop"): "gamescope",
        }
        self.daemon.login1_property = lambda path, _iface, prop: answers[(path, prop)]
        self.assertEqual(self.daemon.session_mode(), "game")
        # Armada's Plasma session file names no desktop.
        answers[(session, "Desktop")] = ""
        self.assertEqual(self.daemon.session_mode(), "desktop")
        answers[(session, "Desktop")] = "KDE"
        self.assertEqual(self.daemon.session_mode(), "desktop")
        answers[(session, "Class")] = "greeter"
        self.assertIsNone(self.daemon.session_mode())
        answers[(session, "Class")] = "user"
        answers[(session, "Type")] = "tty"
        self.assertIsNone(self.daemon.session_mode())
        answers[(powerd.LOGIN1_SEAT_PATH, "ActiveSession")] = ("", "/")
        self.assertIsNone(self.daemon.session_mode())


class GpuGovernorAndSm7125Test(unittest.TestCase):
    SM7125_GPU_OPPS = (
        180_000_000,
        267_000_000,
        355_000_000,
        430_000_000,
        565_000_000,
        650_000_000,
        750_000_000,
    )
    SM7125_POLICY0_KHZ = (
        300_000,
        576_000,
        768_000,
        1_017_600,
        1_248_000,
        1_324_800,
        1_516_800,
        1_612_800,
        1_708_800,
        1_804_800,
    )
    SM7125_POLICY6_KHZ = (
        300_000,
        652_800,
        825_600,
        979_200,
        1_113_600,
        1_267_200,
        1_555_200,
        1_708_800,
        1_843_200,
        1_900_800,
        1_996_800,
        2_112_000,
        2_208_000,
        2_323_200,
    )

    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.factory = ROOT / "system_files/usr/share/armada/power-profiles.conf"
        self.user = self.root / "user-power.conf"
        self.compat = self.root / "compatible"
        self.soc0 = self.root / "soc0"
        self.enterContext(patch.object(powerd, "FACTORY_CONFIG_FILE", self.factory))
        self.enterContext(patch.object(powerd, "CONFIG_FILE", self.user))
        self.enterContext(patch.object(powerd, "DT_COMPATIBLE_PATH", self.compat))
        self.enterContext(patch.object(powerd, "SOC0_DIR", self.soc0))

        self.gpu = self.root / "5000000.gpu"
        self.gpu.mkdir()
        (self.gpu / "available_frequencies").write_text(
            " ".join(str(f) for f in self.SM7125_GPU_OPPS) + "\n"
        )
        (self.gpu / "governor").write_text("simple_ondemand\n")
        (self.gpu / "min_freq").write_text("180000000\n")
        (self.gpu / "max_freq").write_text("750000000\n")

        self.cpufreq = self.root / "cpufreq"
        self.cpufreq.mkdir()
        self.policy0 = self._make_policy(0, self.SM7125_POLICY0_KHZ)
        self.policy6 = self._make_policy(6, self.SM7125_POLICY6_KHZ)

    def _make_policy(self, policy_id, freqs):
        policy = self.cpufreq / f"policy{policy_id}"
        policy.mkdir()
        (policy / "scaling_available_frequencies").write_text(
            " ".join(str(f) for f in freqs) + "\n"
        )
        (policy / "scaling_available_governors").write_text(
            "conservative ondemand userspace powersave performance schedutil\n"
        )
        (policy / "scaling_governor").write_text("schedutil\n")
        (policy / "scaling_min_freq").write_text(f"{freqs[0]}\n")
        (policy / "scaling_max_freq").write_text(f"{freqs[-1]}\n")
        return policy

    def _make_daemon(self, env=None):
        daemon = powerd.ArmadaPower.__new__(powerd.ArmadaPower)
        daemon.env = dict(env or {})
        daemon.load_config()
        daemon.gpu = self.gpu
        daemon.cpu_policies = [self.policy0, self.policy6]
        daemon.gpu_level = "auto"
        daemon.manual_gpu_clock = 0
        daemon.gpu_manual_shown = {}
        daemon.fan_control_signature = None
        daemon.smoothed_temp = 0.0
        daemon.connection = None
        daemon.profile = daemon.default_profile
        daemon.apply_underclock_refs()
        return daemon

    def test_gpu_auto_prefers_msm_ondemand_when_available(self):
        (self.gpu / "available_governors").write_text(
            "userspace powersave performance simple_ondemand msm_ondemand\n"
        )
        daemon = self._make_daemon({"ARMADA_SOC_CLASS": "SM7125", "ARMADA_GPU_STOCK_MAX_MHZ": "750"})
        daemon.profile = "balanced"
        daemon.apply_profile()
        self.assertEqual((self.gpu / "governor").read_text().strip(), "msm_ondemand")
        self.assertEqual((self.gpu / "min_freq").read_text().strip(), "180000000")
        self.assertEqual((self.gpu / "max_freq").read_text().strip(), "750000000")

        daemon.profile = "eco"
        daemon.apply_profile()
        self.assertEqual((self.gpu / "governor").read_text().strip(), "msm_ondemand")
        self.assertEqual((self.gpu / "min_freq").read_text().strip(), "180000000")
        self.assertEqual((self.gpu / "max_freq").read_text().strip(), "565000000")

        daemon.profile = "performance"
        daemon.apply_profile()
        self.assertEqual((self.gpu / "governor").read_text().strip(), "msm_ondemand")
        self.assertEqual((self.gpu / "min_freq").read_text().strip(), "750000000")
        self.assertEqual((self.gpu / "max_freq").read_text().strip(), "750000000")

    def test_gpu_auto_falls_back_to_simple_ondemand_when_msm_ondemand_absent(self):
        (self.gpu / "available_governors").write_text(
            "userspace powersave performance simple_ondemand\n"
        )
        (self.gpu / "governor").write_text("performance\n")
        daemon = self._make_daemon({"ARMADA_SOC_CLASS": "SM8550"})
        daemon.apply_gpu_auto()
        self.assertEqual((self.gpu / "governor").read_text().strip(), "simple_ondemand")

    def test_gpu_auto_unreadable_available_governors_probes_msm_then_simple_ondemand(self):
        daemon = self._make_daemon({"ARMADA_SOC_CLASS": "SM7125"})
        attempted = []
        real_write = powerd.write_text

        def reject_msm(path, value):
            if Path(path) == self.gpu / "governor":
                attempted.append(value)
                if value == "msm_ondemand":
                    return False
            return real_write(path, value)

        with patch.object(powerd, "write_text", reject_msm):
            daemon.apply_gpu_auto()
        self.assertEqual(attempted, ["msm_ondemand", "simple_ondemand"])
        self.assertEqual((self.gpu / "governor").read_text().strip(), "simple_ondemand")

        attempted.clear()
        daemon.apply_gpu_auto()
        self.assertEqual((self.gpu / "governor").read_text().strip(), "msm_ondemand")

    def test_sm7125_underclock_presets_and_soc_detection_cover_joyeuse_and_curtana(self):
        (self.gpu / "available_governors").write_text("msm_ondemand simple_ondemand\n")

        # Joyeuse supplies ARMADA_SOC_CLASS=SM7125 via device-env.
        joyeuse = self._make_daemon({"ARMADA_SOC_CLASS": "SM7125", "ARMADA_GPU_STOCK_MAX_MHZ": "750"})
        self.assertEqual(joyeuse.cpu_device_class(), "SM7125")
        self.assertEqual(
            joyeuse.underclock_config["SM7125"],
            {
                "small": {0: 1_612_800, 6: 1_996_800},
                "medium": {0: 1_516_800, 6: 1_708_800},
                "large": {0: 1_324_800, 6: 1_555_200},
            },
        )
        joyeuse.profile = "eco"
        joyeuse.apply_profile()
        self.assertEqual((self.policy0 / "scaling_max_freq").read_text().strip(), "1324800")
        self.assertEqual((self.policy6 / "scaling_max_freq").read_text().strip(), "1555200")

        joyeuse.profile = "balanced"
        joyeuse.apply_profile()
        self.assertEqual((self.policy0 / "scaling_max_freq").read_text().strip(), "1804800")
        self.assertEqual((self.policy6 / "scaling_max_freq").read_text().strip(), "2323200")

        # Curtana lacks a device-env model entry; root DT compatible resolves SM7125.
        self.compat.write_bytes(b"xiaomi,miatoll\0xiaomi,curtana\0qcom,sm7125\0")
        for level, expected in (
            ("small", ("1612800", "1996800")),
            ("medium", ("1516800", "1708800")),
            ("large", ("1324800", "1555200")),
        ):
            self.user.write_text(f"[profile.balanced]\ncpu_underclock={level}\n")
            curtana = self._make_daemon({})
            self.assertEqual(curtana.cpu_device_class(), "SM7125")
            curtana.profile = "balanced"
            curtana.apply_profile()
            self.assertEqual(
                (
                    (self.policy0 / "scaling_max_freq").read_text().strip(),
                    (self.policy6 / "scaling_max_freq").read_text().strip(),
                ),
                expected,
            )

        # Fallback via /sys/devices/soc0/soc_id (QCOM_ID_SM7125 = 443).
        self.compat.unlink()
        self.soc0.mkdir()
        (self.soc0 / "soc_id").write_text("443\n")
        soc0_daemon = self._make_daemon({})
        self.assertEqual(soc0_daemon.cpu_device_class(), "SM7125")


if __name__ == "__main__":
    unittest.main()
