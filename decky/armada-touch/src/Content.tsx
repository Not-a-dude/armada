import { toaster } from "@decky/api";
import { Focusable, PanelSection } from "@decky/ui";
import { useCallback, useEffect, useRef, useState } from "react";
import {
  getTouchState,
  patchTouchConfig,
  restartTouchService,
  startGyroCalibration,
  triggerTestVibration,
} from "./backend";
import { ArmadaStyles } from "./components/ArmadaStyles";
import { LoadingSkeleton } from "./components/LoadingSkeleton";
import {
  ActionButtonRow,
  PresetSelector,
  ReadOnlyRow,
  SelectRow,
  SliderRow,
  SupportingNote,
  ToggleRow,
} from "./components/widgets";
import { formatPercent, formatScreenMapping, formatSensorLabel, overlaySubtitle } from "./lib/format";
import {
  GYRO_MODE_OPTIONS,
  GYRO_OUTPUT_OPTIONS,
  HAPTIC_OPTIONS,
  gyroModeDescription,
} from "./lib/presets";
import { applyOptimisticPatch, extractErrorMessage } from "./lib/state";
import type { TouchConfig, TouchState } from "./types";

export function Content() {
  const [state, setState] = useState<TouchState | null>(null);
  const [loadError, setLoadError] = useState<string | null>(null);
  const [restarting, setRestarting] = useState(false);
  const [testingPulse, setTestingPulse] = useState(false);
  const [pulseFeedback, setPulseFeedback] = useState<string | null>(null);
  const [calibrationNote, setCalibrationNote] = useState<string | null>(null);
  const [showAdvanced, setShowAdvanced] = useState(false);

  const mounted = useRef(true);
  const saveTimer = useRef<number | null>(null);
  const pendingPatch = useRef<Partial<TouchConfig>>({});
  const pulseTimer = useRef<number | null>(null);

  const load = useCallback(async () => {
    setLoadError(null);
    try {
      const next = await getTouchState();
      if (mounted.current) {
        setState(next);
      }
    } catch (error) {
      if (mounted.current) {
        setLoadError(extractErrorMessage(error));
      }
    }
  }, []);

  useEffect(() => {
    mounted.current = true;
    void load();
    return () => {
      mounted.current = false;
      if (saveTimer.current !== null) {
        window.clearTimeout(saveTimer.current);
      }
      if (pulseTimer.current !== null) {
        window.clearTimeout(pulseTimer.current);
      }
    };
  }, [load]);

  useEffect(() => {
    if (!state?.status.gyro_calibrating) {
      return;
    }
    const timer = window.setInterval(() => {
      getTouchState()
        .then((next) => {
          if (!mounted.current) return;
          setState(next);
          if (!next.status.gyro_calibrating) {
            if (next.status.gyro_calibration_error) {
              setCalibrationNote(next.status.gyro_calibration_error);
            } else if (next.status.gyro_calibrated) {
              setCalibrationNote("Gyroscope calibrated.");
            }
          }
        })
        .catch(() => {});
    }, 450);
    return () => window.clearInterval(timer);
  }, [state?.status.gyro_calibrating]);

  const flushPatch = useCallback(async () => {
    const changes = pendingPatch.current;
    pendingPatch.current = {};
    saveTimer.current = null;
    if (Object.keys(changes).length === 0) {
      return;
    }
    try {
      const updated = await patchTouchConfig(changes);
      if (mounted.current) {
        setState((prev) => {
          if (!prev) return updated;
          return {
            status: updated.status,
            config: { ...updated.config, ...pendingPatch.current },
          };
        });
      }
    } catch (error) {
      toaster.toast({ title: "Armada Touch", body: extractErrorMessage(error) });
      void load();
    }
  }, [load]);

  const updateConfig = useCallback(
    (changes: Partial<TouchConfig>, immediate = false) => {
      setState((current) => applyOptimisticPatch(current, changes));
      pendingPatch.current = { ...pendingPatch.current, ...changes };
      if (saveTimer.current !== null) {
        window.clearTimeout(saveTimer.current);
        saveTimer.current = null;
      }
      if (immediate) {
        void flushPatch();
      } else {
        saveTimer.current = window.setTimeout(() => {
          void flushPatch();
        }, 120);
      }
    },
    [flushPatch],
  );

  const handleRestartService = useCallback(async () => {
    if (restarting) return;
    setRestarting(true);
    setLoadError(null);
    try {
      const next = await restartTouchService();
      if (mounted.current) {
        setState(next);
      }
    } catch (error) {
      if (mounted.current) {
        setLoadError(extractErrorMessage(error));
      }
    } finally {
      if (mounted.current) {
        setRestarting(false);
      }
    }
  }, [restarting]);

  const handleTestVibration = useCallback(async () => {
    if (testingPulse) return;
    setTestingPulse(true);
    try {
      const res = await triggerTestVibration();
      if (!mounted.current) return;
      setState({ config: res.config, status: res.status });
      setPulseFeedback(res.triggered ? "Pulse sent" : "No vibration motor responded");
      if (pulseTimer.current !== null) {
        window.clearTimeout(pulseTimer.current);
      }
      pulseTimer.current = window.setTimeout(() => {
        if (mounted.current) setPulseFeedback(null);
      }, 1800);
    } catch (error) {
      toaster.toast({ title: "Armada Touch", body: extractErrorMessage(error) });
    } finally {
      if (mounted.current) {
        setTestingPulse(false);
      }
    }
  }, [testingPulse]);

  const handleCalibrateGyro = useCallback(async () => {
    setCalibrationNote(null);
    try {
      const next = await startGyroCalibration();
      if (mounted.current) {
        setState(next);
      }
    } catch (error) {
      if (mounted.current) {
        setCalibrationNote(extractErrorMessage(error));
      }
    }
  }, []);

  if (!state && loadError !== null) {
    return (
      <div className="armada-touch-root">
        <ArmadaStyles />
        <PanelSection>
          <div className="armada-touch-banner" role="alert">
            <p className="armada-touch-banner-title">Could not load touch controls</p>
            <p className="armada-touch-banner-body">{loadError}</p>
          </div>
          <ActionButtonRow variant="primary" disabled={restarting} onClick={handleRestartService}>
            {restarting ? "Restarting Touch Service..." : "Restart Touch Service"}
          </ActionButtonRow>
          <ActionButtonRow bottomSeparator="none" disabled={restarting} onClick={() => void load()}>
            Try Again
          </ActionButtonRow>
        </PanelSection>
      </div>
    );
  }

  if (!state) {
    return (
      <div className="armada-touch-root">
        <ArmadaStyles />
        <LoadingSkeleton />
      </div>
    );
  }

  const { config, status } = state;

  return (
    <div className="armada-touch-root">
      <ArmadaStyles />

      {!status.running ? (
        <PanelSection>
          <div className="armada-touch-banner" role="alert">
            <p className="armada-touch-banner-title">Touch controls service is stopped</p>
            <p className="armada-touch-banner-body">
              Changes below are saved and will take effect as soon as the service restarts.
            </p>
          </div>
          <ActionButtonRow
            variant="primary"
            bottomSeparator="none"
            disabled={restarting}
            onClick={handleRestartService}
          >
            {restarting ? "Starting Touch Service..." : "Restart Touch Service"}
          </ActionButtonRow>
        </PanelSection>
      ) : null}

      {status.running && !status.touch_supported ? (
        <PanelSection>
          <SupportingNote>No touchscreen was found on this device.</SupportingNote>
          <ActionButtonRow bottomSeparator="none" onClick={() => void load()}>
            Check Again
          </ActionButtonRow>
        </PanelSection>
      ) : null}

      <PanelSection title="Overlay & Layout">
        <ToggleRow
          label="On-Screen Controls"
          description={overlaySubtitle(config, status)}
          value={config.enabled}
          onChange={(enabled) => updateConfig({ enabled }, true)}
        />
        <PresetSelector
          value={config.preset}
          onChange={(preset) => updateConfig({ preset }, true)}
        />
        <SliderRow
          label="Opacity"
          value={config.opacity}
          min={15}
          max={95}
          step={5}
          formatValue={formatPercent}
          onChange={(opacity) => updateConfig({ opacity })}
        />
        <SliderRow
          label="Button Size"
          value={config.scale}
          min={75}
          max={135}
          step={5}
          formatValue={formatPercent}
          onChange={(scale) => updateConfig({ scale })}
        />
        <ToggleRow
          bottomSeparator="none"
          label="Hide When Controller Connects"
          description="Steps aside automatically when a physical gamepad is plugged in or paired."
          value={config.auto_hide_controller}
          onChange={(auto_hide_controller) => updateConfig({ auto_hide_controller }, true)}
        />
      </PanelSection>

      <PanelSection title="Vibration">
        {status.running && !status.haptics_supported ? (
          <SupportingNote>Physical vibration is unavailable on this device.</SupportingNote>
        ) : (
          <>
            <SelectRow
              label="Button Feel"
              description="Short tap feedback when pressing on-screen controls."
              value={config.haptic_level}
              options={HAPTIC_OPTIONS}
              onChange={(haptic_level) => updateConfig({ haptic_level }, true)}
            />
            <ToggleRow
              label="In-Game Rumble"
              description="Plays controller rumble effects sent by games."
              value={config.game_rumble}
              onChange={(game_rumble) => updateConfig({ game_rumble }, true)}
            />
            <ActionButtonRow
              bottomSeparator="none"
              disabled={!status.running || testingPulse}
              description={
                pulseFeedback ? (
                  <span className="armada-touch-inline-status" role="status">
                    {pulseFeedback}
                  </span>
                ) : (
                  "Plays a short test pulse at the current intensity."
                )
              }
              onClick={handleTestVibration}
            >
              {testingPulse ? "Testing Vibration..." : "Test Vibration"}
            </ActionButtonRow>
          </>
        )}
      </PanelSection>

      <PanelSection title="Gyro Aiming">
        {status.running && !status.gyro_supported ? (
          <SupportingNote>
            Motion aiming is unavailable because no gyroscope was found on this device.
          </SupportingNote>
        ) : (
          <>
            <SelectRow
              label="Activate Gyro"
              description={gyroModeDescription(config.gyro_mode)}
              value={config.gyro_mode}
              options={GYRO_MODE_OPTIONS}
              bottomSeparator={config.gyro_mode === "off" ? "standard" : "standard"}
              onChange={(gyro_mode) => updateConfig({ gyro_mode }, true)}
            />
            {config.gyro_mode !== "off" ? (
              <>
                <SelectRow
                  label="Aim Output"
                  description={
                    config.gyro_output === "mouse"
                      ? "Sends direct camera movement for games that support mouse look."
                      : "Blends motion aiming into the virtual right stick."
                  }
                  value={config.gyro_output}
                  options={GYRO_OUTPUT_OPTIONS}
                  onChange={(gyro_output) => updateConfig({ gyro_output }, true)}
                />
                <SliderRow
                  label="Gyro Sensitivity"
                  value={config.gyro_sensitivity}
                  min={25}
                  max={250}
                  step={5}
                  formatValue={formatPercent}
                  onChange={(gyro_sensitivity) => updateConfig({ gyro_sensitivity })}
                />
              </>
            ) : null}
            <ActionButtonRow
              bottomSeparator="none"
              disabled={!status.running || status.gyro_calibrating}
              description={
                status.gyro_calibrating ? (
                  "Calibrating, keep the device still on a flat surface..."
                ) : calibrationNote ? (
                  <span className="armada-touch-inline-status" role="status">
                    {calibrationNote}
                  </span>
                ) : (
                  "Place the device on a flat surface and keep it still for 1.5 seconds."
                )
              }
              onClick={handleCalibrateGyro}
            >
              {status.gyro_calibrating ? "Calibrating Gyro..." : "Calibrate Gyro"}
            </ActionButtonRow>
          </>
        )}
      </PanelSection>

      <PanelSection>
        <Focusable
          onActivate={() => setShowAdvanced((open) => !open)}
        >
          <button
            type="button"
            className="armada-touch-disclosure-btn"
            aria-expanded={showAdvanced}
            aria-controls="armada-touch-advanced-region"
            onClick={() => setShowAdvanced((open) => !open)}
          >
            <span>Advanced</span>
            <span aria-hidden="true">{showAdvanced ? "Hide" : "Show"}</span>
          </button>
        </Focusable>

        {showAdvanced ? (
          <div id="armada-touch-advanced-region" className="armada-touch-advanced-panel">
            <ToggleRow
              label="Floating Left Stick"
              description="Centers the left stick wherever your thumb touches down."
              value={config.left_stick_floating}
              onChange={(left_stick_floating) => updateConfig({ left_stick_floating }, true)}
            />
            <ReadOnlyRow
              label="Touch Service"
              description={status.running ? "Running" : "Stopped"}
            />
            <ReadOnlyRow
              label="Touch Panel"
              description={formatSensorLabel(status.touch_supported, status.touch_device)}
            />
            <ReadOnlyRow
              label="Motion Sensor"
              description={formatSensorLabel(status.gyro_supported, status.gyro_backend)}
            />
            <ReadOnlyRow
              label="Vibration Motor"
              description={formatSensorLabel(status.haptics_supported, status.haptics_backend)}
            />
            <ReadOnlyRow
              label="Screen Mapping"
              description={formatScreenMapping(status)}
            />
            <ActionButtonRow
              bottomSeparator="none"
              disabled={restarting}
              onClick={handleRestartService}
            >
              {restarting ? "Restarting Touch Service..." : "Restart Touch Service"}
            </ActionButtonRow>
          </div>
        ) : null}
      </PanelSection>
    </div>
  );
}
