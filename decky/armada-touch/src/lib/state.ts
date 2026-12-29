import type { TouchConfig, TouchState } from "../types";

export function applyOptimisticPatch(current: TouchState | null, patch: Partial<TouchConfig>): TouchState | null {
  if (!current) {
    return null;
  }
  return {
    ...current,
    config: {
      ...current.config,
      ...patch,
    },
  };
}

export function extractErrorMessage(error: unknown): string {
  if (error instanceof Error && error.message) {
    return error.message;
  }
  const text = String(error ?? "").trim();
  return text || "Unexpected error while talking to touch controls.";
}
