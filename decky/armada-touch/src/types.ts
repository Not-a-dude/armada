export type LayoutPreset = "standard" | "compact" | "shooter" | "arcade";
export type HapticLevel = "off" | "light" | "medium" | "strong";
export type GyroMode = "right_stick_touch" | "l2_aim" | "always" | "off";
export type GyroOutput = "right_stick" | "mouse";
export type RotationChoice = "auto" | "0" | "90" | "180" | "270";

export interface TouchConfig {
  enabled: boolean;
  preset: LayoutPreset;
  opacity: number;
  scale: number;
  auto_hide_controller: boolean;
  left_stick_floating: boolean;
  haptic_level: HapticLevel;
  game_rumble: boolean;
  gyro_mode: GyroMode;
  gyro_output: GyroOutput;
  gyro_sensitivity: number;
  gyro_invert_x: boolean;
  gyro_invert_y: boolean;
  gyro_bias: [number, number, number];
  rotation: RotationChoice;
}

export interface TouchStatus {
  running: boolean;
  overlay_visible: boolean;
  steam_ui_focused: boolean;
  quick_hidden: boolean;
  physical_controller_connected: boolean;
  touch_supported: boolean;
  touch_device: string | null;
  gyro_supported: boolean;
  gyro_backend: string | null;
  gyro_calibrating: boolean;
  gyro_calibrated: boolean;
  gyro_calibration_error: string | null;
  haptics_supported: boolean;
  haptics_backend: string | null;
  display: string | null;
  resolution: [number, number];
  rotation_deg: number;
}

export interface TouchState {
  config: TouchConfig;
  status: TouchStatus;
}

export interface DropdownChoice<T = string> {
  data: T;
  label: string;
}
