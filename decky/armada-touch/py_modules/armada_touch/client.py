import glob
import json
import math
import os
import socket
import subprocess
import tempfile
import time
from pathlib import Path

try:
    import pwd
except ImportError:
    pwd = None  # type: ignore[assignment]

PRESETS = ("standard", "compact", "shooter", "arcade")
HAPTIC_LEVELS = ("off", "light", "medium", "strong")
GYRO_MODES = ("right_stick_touch", "l2_aim", "always", "off")
GYRO_OUTPUTS = ("right_stick", "mouse")
ROTATIONS = ("auto", "0", "90", "180", "270")


def _session_user_info() -> tuple[str, int, int, Path]:
    user = os.environ.get("ARMADA_SESSION_USER", "armada")
    if pwd is not None:
        try:
            entry = pwd.getpwnam(user)
            return (user, entry.pw_uid, entry.pw_gid, Path(entry.pw_dir))
        except KeyError:
            pass
    uid = os.getuid() if hasattr(os, "getuid") else 1000
    gid = os.getgid() if hasattr(os, "getgid") else 1000
    return (user, uid, gid, Path.home())


def _resolve_socket_path() -> Path:
    override = os.environ.get("ARMADA_TOUCH_SOCKET")
    if override:
        return Path(override)
    _, uid, _, _ = _session_user_info()
    candidate = Path(f"/run/user/{uid}/armada-touch.sock")
    if candidate.exists():
        return candidate
    for match in sorted(glob.glob("/run/user/*/armada-touch.sock")):
        return Path(match)
    return candidate


def _resolve_config_path() -> Path:
    override = os.environ.get("ARMADA_TOUCH_CONFIG")
    if override:
        return Path(override)
    _, _, _, home = _session_user_info()
    return home / ".config" / "armada-touch" / "config.json"


def _default_config() -> dict:
    return {
        "enabled": True,
        "preset": "standard",
        "opacity": 55,
        "scale": 100,
        "auto_hide_controller": True,
        "left_stick_floating": True,
        "haptic_level": "medium",
        "game_rumble": True,
        "gyro_mode": "right_stick_touch",
        "gyro_output": "right_stick",
        "gyro_sensitivity": 100,
        "gyro_invert_x": False,
        "gyro_invert_y": False,
        "gyro_bias": [0.0, 0.0, 0.0],
        "rotation": "auto",
    }


def _clamp_int(val: int, low: int, high: int) -> int:
    return low if val < low else high if val > high else val


def _normalize_config(raw: dict | None) -> dict:
    cfg = _default_config()
    if not isinstance(raw, dict):
        return cfg
    if isinstance(raw.get("enabled"), bool):
        cfg["enabled"] = raw["enabled"]
    if raw.get("preset") in PRESETS:
        cfg["preset"] = raw["preset"]
    for key, low, high in (("opacity", 15, 95), ("scale", 75, 135), ("gyro_sensitivity", 25, 250)):
        val = raw.get(key)
        if isinstance(val, (int, float)) and not isinstance(val, bool) and math.isfinite(val):
            cfg[key] = _clamp_int(int(round(val)), low, high)
    for key in ("auto_hide_controller", "left_stick_floating", "game_rumble", "gyro_invert_x", "gyro_invert_y"):
        if isinstance(raw.get(key), bool):
            cfg[key] = raw[key]
    if raw.get("haptic_level") in HAPTIC_LEVELS:
        cfg["haptic_level"] = raw["haptic_level"]
    if raw.get("gyro_mode") in GYRO_MODES:
        cfg["gyro_mode"] = raw["gyro_mode"]
    if raw.get("gyro_output") in GYRO_OUTPUTS:
        cfg["gyro_output"] = raw["gyro_output"]
    if str(raw.get("rotation", "")) in ROTATIONS:
        cfg["rotation"] = str(raw["rotation"])
    bias = raw.get("gyro_bias")
    if isinstance(bias, (list, tuple)) and len(bias) == 3:
        try:
            vals = [float(x) for x in bias]
            if all(math.isfinite(v) and abs(v) < 5.0 for v in vals):
                cfg["gyro_bias"] = vals
        except (TypeError, ValueError):
            pass
    return cfg


def _load_offline_config() -> dict:
    path = _resolve_config_path()
    try:
        return _normalize_config(json.loads(path.read_text(encoding="utf-8")))
    except (OSError, json.JSONDecodeError):
        return _default_config()


def _save_offline_config(cfg: dict) -> None:
    path = _resolve_config_path()
    _, uid, gid, _ = _session_user_info()
    path.parent.mkdir(parents=True, exist_ok=True)
    if hasattr(os, "chown") and os.geteuid() == 0:
        try:
            os.chown(path.parent, uid, gid)
        except OSError:
            pass
    fd, tmp_name = tempfile.mkstemp(prefix=".config.", dir=str(path.parent))
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as handle:
            json.dump(cfg, handle, indent=2, sort_keys=True)
            handle.write("\n")
        if hasattr(os, "chown") and os.geteuid() == 0:
            try:
                os.chown(tmp_name, uid, gid)
            except OSError:
                pass
        os.replace(tmp_name, path)
    except Exception:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise


def _offline_status() -> dict:
    return {
        "running": False,
        "overlay_visible": False,
        "steam_ui_focused": True,
        "quick_hidden": False,
        "physical_controller_connected": False,
        "touch_supported": True,
        "touch_device": None,
        "gyro_supported": False,
        "gyro_backend": None,
        "gyro_calibrating": False,
        "gyro_calibrated": False,
        "gyro_calibration_error": None,
        "haptics_supported": False,
        "haptics_backend": None,
        "display": None,
        "resolution": [0, 0],
        "rotation_deg": 0,
    }


def _ipc_call(payload: dict, timeout: float = 1.5) -> dict | None:
    if not hasattr(socket, "AF_UNIX"):
        return None
    sock_file = _resolve_socket_path()
    if not sock_file.exists():
        return None
    try:
        with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
            client.settimeout(timeout)
            client.connect(str(sock_file))
            client.sendall((json.dumps(payload) + "\n").encode("utf-8"))
            raw = b""
            while b"\n" not in raw and len(raw) < 65536:
                chunk = client.recv(4096)
                if not chunk:
                    break
                raw += chunk
            if not raw:
                return None
            return json.loads(raw.decode("utf-8").strip())
    except (OSError, json.JSONDecodeError):
        return None


def get_state() -> dict:
    reply = _ipc_call({"cmd": "get_state"})
    if reply and reply.get("ok"):
        return {"config": reply["config"], "status": reply["status"]}
    return {"config": _load_offline_config(), "status": _offline_status()}


def patch_config(changes: dict) -> dict:
    if not isinstance(changes, dict):
        raise ValueError("Invalid configuration update.")
    reply = _ipc_call({"cmd": "patch_config", "changes": changes})
    if reply:
        if not reply.get("ok"):
            raise RuntimeError(str(reply.get("error") or "Could not apply touch settings."))
        return {"config": reply["config"], "status": reply["status"]}
    merged = _load_offline_config()
    merged.update(changes)
    saved = _normalize_config(merged)
    _save_offline_config(saved)
    return {"config": saved, "status": _offline_status()}


def test_vibration() -> dict:
    reply = _ipc_call({"cmd": "test_vibration"})
    if reply and reply.get("ok"):
        return {
            "triggered": bool(reply.get("triggered")),
            "config": reply["config"],
            "status": reply["status"],
        }
    raise RuntimeError("Touch controls service is not running.")


def calibrate_gyro() -> dict:
    reply = _ipc_call({"cmd": "calibrate_gyro"}, timeout=2.0)
    if reply:
        if not reply.get("ok"):
            raise RuntimeError(str(reply.get("error") or "Could not start gyro calibration."))
        return {"config": reply["config"], "status": reply["status"]}
    raise RuntimeError("Touch controls service is not running.")


def restart_service() -> dict:
    user, uid, _, _ = _session_user_info()
    commands = [
        ["/usr/bin/systemctl", "--user", f"-M{user}@", "restart", "armada-touchd.service"],
        [
            "/usr/sbin/runuser",
            "-u",
            user,
            "--",
            "/usr/bin/env",
            f"XDG_RUNTIME_DIR=/run/user/{uid}",
            f"DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/{uid}/bus",
            "/usr/bin/systemctl",
            "--user",
            "restart",
            "armada-touchd.service",
        ],
    ]
    started = False
    for cmd in commands:
        try:
            proc = subprocess.run(cmd, check=False, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=5)
            if proc.returncode == 0:
                started = True
                break
        except (OSError, subprocess.SubprocessError):
            continue

    deadline = time.monotonic() + 1.5
    while time.monotonic() < deadline:
        reply = _ipc_call({"cmd": "get_state"}, timeout=0.4)
        if reply and reply.get("ok"):
            return {"config": reply["config"], "status": reply["status"]}
        time.sleep(0.1)

    if not started:
        raise RuntimeError("Could not restart armada-touchd.service.")
    return get_state()
