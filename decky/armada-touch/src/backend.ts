import { call as deckyCall } from "@decky/api";
import { extractErrorMessage } from "./lib/state";
import type { TouchConfig, TouchState } from "./types";

const call = async <Args extends unknown[], Result>(route: string, ...args: Args): Promise<Result> => {
  try {
    return await deckyCall<Args, Result>(route, ...args);
  } catch (error) {
    throw new Error(extractErrorMessage(error));
  }
};

export const getTouchState = () => call<[], TouchState>("get_state");
export const patchTouchConfig = (changes: Partial<TouchConfig>) =>
  call<[Partial<TouchConfig>], TouchState>("patch_config", changes);
export const triggerTestVibration = () =>
  call<[], TouchState & { triggered: boolean }>("test_vibration");
export const startGyroCalibration = () =>
  call<[], TouchState>("calibrate_gyro");
export const restartTouchService = () =>
  call<[], TouchState>("restart_service");
