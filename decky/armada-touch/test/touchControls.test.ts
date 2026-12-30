import assert from "node:assert/strict";
import test from "node:test";
import { formatPercent, formatScreenMapping, formatSensorLabel, overlaySubtitle } from "../src/lib/format.ts";
import { GYRO_MODE_OPTIONS, HAPTIC_OPTIONS, LAYOUT_PRESETS, gyroModeDescription, presetSummary } from "../src/lib/presets.ts";
import { applyOptimisticPatch, extractErrorMessage } from "../src/lib/state.ts";
import type { TouchConfig, TouchState, TouchStatus } from "../src/types.ts";

const sampleConfig: TouchConfig = {
  enabled: true,
  preset: "standard",
  opacity: 55,
  scale: 100,
  auto_hide_controller: true,
  left_stick_floating: true,
  haptic_level: "medium",
  game_rumble: true,
  gyro_mode: "right_stick_touch",
  gyro_output: "right_stick",
  gyro_sensitivity: 100,
  gyro_invert_x: false,
  gyro_invert_y: false,
  gyro_bias: [0, 0, 0],
  rotation: "auto",
};

const sampleStatus: TouchStatus = {
  running: true,
  overlay_visible: true,
  steam_ui_focused: false,
  quick_hidden: false,
  physical_controller_connected: false,
  touch_supported: true,
  touch_device: "fts_ts",
  gyro_supported: true,
  gyro_backend: "Qualcomm SSC gyroscope",
  gyro_calibrating: false,
  gyro_calibrated: true,
  gyro_calibration_error: null,
  haptics_supported: true,
  haptics_backend: "Awinic AW8624 LRA (/dev/i2c-4)",
  display: ":0",
  resolution: [2400, 1080],
  rotation_deg: 90,
};

test("layout presets expose all four named consumer presets with plain ASCII summaries", () => {
  assert.deepEqual(
    LAYOUT_PRESETS.map((p) => p.id),
    ["standard", "compact", "shooter", "arcade"],
  );
  for (const preset of LAYOUT_PRESETS) {
    const summary = presetSummary(preset.id);
    assert.ok(summary.length > 10);
    assert.ok(!/[\u2013\u2014]/.test(summary));
  }
});

test("haptic and gyro mode options cover required human choices without developer jargon", () => {
  assert.deepEqual(
    HAPTIC_OPTIONS.map((o) => o.data),
    ["off", "light", "medium", "strong"],
  );
  assert.deepEqual(
    GYRO_MODE_OPTIONS.map((o) => o.data),
    ["right_stick_touch", "l2_aim", "always", "off"],
  );
  for (const opt of GYRO_MODE_OPTIONS) {
    const desc = gyroModeDescription(opt.data);
    assert.ok(desc.length > 8);
    assert.ok(!/uinput|EV_FF|IIO|EVIOCGRAB/i.test(desc));
  }
});

test("overlaySubtitle reflects offline, disabled, auto-hidden controller, and active states", () => {
  assert.match(overlaySubtitle(sampleConfig, { ...sampleStatus, running: false }), /service starts/i);
  assert.match(overlaySubtitle({ ...sampleConfig, enabled: false }, sampleStatus), /Turn on/i);
  assert.match(
    overlaySubtitle(sampleConfig, { ...sampleStatus, physical_controller_connected: true }),
    /physical controller/i,
  );
  assert.match(overlaySubtitle(sampleConfig, sampleStatus), /Appears automatically/i);
});

test("formatting helpers produce stable tabular values and clean fallbacks", () => {
  assert.equal(formatPercent(55.4), "55%");
  assert.equal(formatScreenMapping(sampleStatus), "2400 x 1080 (90 deg)");
  assert.equal(formatScreenMapping({ ...sampleStatus, resolution: [0, 0] }), "Waiting for game display");
  assert.equal(formatSensorLabel(true, "fts_ts"), "fts_ts");
  assert.equal(formatSensorLabel(false, null), "Not detected");
});

test("applyOptimisticPatch updates config immutably without mutating previous state", () => {
  const initial: TouchState = { config: { ...sampleConfig }, status: { ...sampleStatus } };
  const next = applyOptimisticPatch(initial, { preset: "shooter", opacity: 70 });
  assert.ok(next);
  assert.equal(next.config.preset, "shooter");
  assert.equal(next.config.opacity, 70);
  assert.equal(initial.config.preset, "standard");
  assert.equal(extractErrorMessage(new Error("Service unavailable")), "Service unavailable");
});

test("all TypeScript and TSX source files resolve imports cleanly and obey ASCII/antislop rules", async () => {
  const fs = await import("node:fs");
  const path = await import("node:path");
  const url = await import("node:url");

  const srcDir = path.resolve(path.dirname(url.fileURLToPath(import.meta.url)), "../src");
  const allowedExternals = new Set(["@decky/api", "@decky/ui", "react"]);

  function collectFiles(dir: string): string[] {
    const out: string[] = [];
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) out.push(...collectFiles(full));
      else if (/\.(ts|tsx)$/.test(entry.name)) out.push(full);
    }
    return out;
  }

  const files = collectFiles(srcDir);
  assert.ok(files.length >= 9);

  for (const file of files) {
    const content = fs.readFileSync(file, "utf8");
    assert.ok(!/[\u2013\u2014]/.test(content), `Em or en dash found in ${file}`);
    const importRe = /from\s+["']([^"']+)["']/g;
    let match: RegExpExecArray | null;
    while ((match = importRe.exec(content)) !== null) {
      const spec = match[1];
      if (spec.startsWith(".")) {
        const base = path.resolve(path.dirname(file), spec);
        const candidates = [base, `${base}.ts`, `${base}.tsx`, path.join(base, "index.ts"), path.join(base, "index.tsx")];
        assert.ok(
          candidates.some((c) => fs.existsSync(c)),
          `Unresolved relative import '${spec}' in ${file}`,
        );
      } else {
        assert.ok(allowedExternals.has(spec), `Unshipped external package '${spec}' in ${file}`);
      }
    }
  }
});
