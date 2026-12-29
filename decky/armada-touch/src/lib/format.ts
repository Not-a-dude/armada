import type { TouchConfig, TouchStatus } from "../types";

export function formatPercent(value: number): string {
  const clean = Number.isFinite(value) ? Math.round(value) : 0;
  return `${clean}%`;
}

export function overlaySubtitle(config: TouchConfig, status: TouchStatus): string {
  if (!status.running) {
    return "Preferences are saved and will apply when the service starts.";
  }
  if (!config.enabled) {
    return "Turn on to play games using the touchscreen.";
  }
  if (config.auto_hide_controller && status.physical_controller_connected) {
    return "Hidden right now because a physical controller is connected.";
  }
  if (status.quick_hidden) {
    return "Temporarily hidden by a three-finger tap.";
  }
  return "Appears automatically inside games and steps aside in Steam menus.";
}

export function formatScreenMapping(status: TouchStatus): string {
  const [w, h] = status.resolution || [0, 0];
  if (w <= 0 || h <= 0) {
    return "Waiting for game display";
  }
  return `${w} x ${h} (${status.rotation_deg} deg)`;
}

export function formatSensorLabel(supported: boolean, name: string | null): string {
  if (!supported || !name) {
    return "Not detected";
  }
  return name;
}
