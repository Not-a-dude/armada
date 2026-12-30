import type { GyroMode, GyroOutput, HapticLevel, LayoutPreset } from "../types";

export interface PresetOption {
  id: LayoutPreset;
  title: string;
  tag: string;
  summary: string;
}

export const LAYOUT_PRESETS: readonly PresetOption[] = [
  {
    id: "standard",
    title: "Standard",
    tag: "Console layout",
    summary: "Dual analog sticks, D-pad, face buttons, and shoulder triggers.",
  },
  {
    id: "compact",
    title: "Compact",
    tag: "Phone reach",
    summary: "Pulls controls into the lower corners for comfortable thumb reach.",
  },
  {
    id: "shooter",
    title: "Shooter / Claw",
    tag: "Aim pad + triggers",
    summary: "Wider right aim pad with raised L2 and R2 triggers for claw grip.",
  },
  {
    id: "arcade",
    title: "Minimal Arcade",
    tag: "2D and retro",
    summary: "Large D-pad and action buttons without analog sticks.",
  },
];

export const HAPTIC_OPTIONS: readonly { data: HapticLevel; label: string }[] = [
  { data: "off", label: "Off" },
  { data: "light", label: "Light" },
  { data: "medium", label: "Medium" },
  { data: "strong", label: "Strong" },
];

export const GYRO_MODE_OPTIONS: readonly { data: GyroMode; label: string }[] = [
  { data: "right_stick_touch", label: "Right Stick Touch" },
  { data: "l2_aim", label: "While Aiming (L2)" },
  { data: "always", label: "Always On" },
  { data: "off", label: "Off" },
];

export const GYRO_OUTPUT_OPTIONS: readonly { data: GyroOutput; label: string }[] = [
  { data: "right_stick", label: "Right Stick" },
  { data: "mouse", label: "Mouse Aim" },
];

export function presetSummary(preset: LayoutPreset): string {
  const match = LAYOUT_PRESETS.find((item) => item.id === preset);
  return match ? match.summary : LAYOUT_PRESETS[0].summary;
}

export function gyroModeDescription(mode: GyroMode): string {
  switch (mode) {
    case "right_stick_touch":
      return "Aims with motion only while your thumb rests on the right stick.";
    case "l2_aim":
      return "Aims with motion while holding the L2 left trigger.";
    case "always":
      return "Keeps motion aiming active throughout gameplay.";
    case "off":
      return "Turns motion aiming off.";
  }
}
