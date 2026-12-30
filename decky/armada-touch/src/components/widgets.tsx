import { ButtonItem, DialogButtonPrimary, DropdownItem, Field, Focusable, PanelSectionRow, SliderField, ToggleField } from "@decky/ui";
import type { ButtonItemProps, FieldProps, SliderFieldProps } from "@decky/ui";
import type { ReactNode } from "react";
import { LAYOUT_PRESETS, presetSummary } from "../lib/presets";
import type { DropdownChoice, LayoutPreset } from "../types";

type Separator = "standard" | "thick" | "none";

export function ControlRow({ children }: { children: ReactNode }) {
  return <PanelSectionRow>{children}</PanelSectionRow>;
}

export function SupportingNote({ children, bottomSeparator = "none" }: { children: ReactNode; bottomSeparator?: Separator }) {
  return (
    <ControlRow>
      <Field description={children} bottomSeparator={bottomSeparator} focusable highlightOnFocus />
    </ControlRow>
  );
}

export function ReadOnlyRow({ label, description, bottomSeparator = "standard" }: Pick<FieldProps, "label" | "description" | "bottomSeparator">) {
  return (
    <ControlRow>
      <Field
        label={label}
        description={<span className="armada-touch-tabular">{description}</span>}
        focusable
        highlightOnFocus
        bottomSeparator={bottomSeparator}
      />
    </ControlRow>
  );
}

export function ToggleRow({
  label,
  description,
  value,
  disabled,
  onChange,
  bottomSeparator = "standard",
}: {
  label: ReactNode;
  description?: ReactNode;
  value: boolean;
  disabled?: boolean;
  onChange: (next: boolean) => void;
  bottomSeparator?: Separator;
}) {
  return (
    <ControlRow>
      <ToggleField
        label={label}
        description={description}
        checked={value}
        disabled={disabled}
        onChange={onChange}
        bottomSeparator={bottomSeparator}
      />
    </ControlRow>
  );
}

export function SelectRow<T extends string>({
  label,
  description,
  value,
  options,
  disabled,
  onChange,
  bottomSeparator = "standard",
}: {
  label: ReactNode;
  description?: ReactNode;
  value: T;
  options: readonly DropdownChoice<T>[];
  disabled?: boolean;
  onChange: (next: T) => void;
  bottomSeparator?: Separator;
}) {
  return (
    <ControlRow>
      <DropdownItem
        label={label}
        description={description}
        bottomSeparator={bottomSeparator}
        layout="below"
        disabled={disabled}
        selectedOption={value}
        rgOptions={[...options]}
        onChange={(option) => onChange(option.data as T)}
      />
    </ControlRow>
  );
}

export function SliderRow({
  label,
  description,
  value,
  min,
  max,
  step,
  disabled,
  formatValue,
  onChange,
  bottomSeparator = "standard",
}: Omit<SliderFieldProps, "label" | "onChange" | "value"> & {
  label: ReactNode;
  description?: ReactNode;
  value: number;
  min: number;
  max: number;
  step: number;
  disabled?: boolean;
  formatValue: (val: number) => string;
  onChange: (next: number) => void;
  bottomSeparator?: Separator;
}) {
  return (
    <ControlRow>
      <SliderField
        bottomSeparator={bottomSeparator}
        childrenContainerWidth="max"
        label={
          <span className="armada-touch-slider-label">
            <span>{label}</span>
            <span className="armada-touch-slider-value">{formatValue(value)}</span>
          </span>
        }
        description={description}
        value={value}
        min={min}
        max={max}
        step={step}
        showValue={false}
        disabled={disabled}
        onChange={onChange}
      />
    </ControlRow>
  );
}

export function ActionButtonRow({
  children,
  variant = "secondary",
  bottomSeparator = "standard",
  ...props
}: ButtonItemProps & { variant?: "primary" | "secondary" }) {
  if (variant === "primary") {
    const { layout, onClick, disabled, ...fieldProps } = props;
    return (
      <ControlRow>
        <Field
          {...fieldProps}
          childrenLayout={layout || "below"}
          childrenContainerWidth="max"
          bottomSeparator={bottomSeparator}
          disabled={disabled}
        >
          <DialogButtonPrimary disabled={disabled} onClick={onClick}>
            {children}
          </DialogButtonPrimary>
        </Field>
      </ControlRow>
    );
  }
  return (
    <ControlRow>
      <ButtonItem {...props} layout={props.layout || "below"} bottomSeparator={bottomSeparator}>
        {children}
      </ButtonItem>
    </ControlRow>
  );
}

export function PresetSelector({
  value,
  disabled,
  onChange,
}: {
  value: LayoutPreset;
  disabled?: boolean;
  onChange: (preset: LayoutPreset) => void;
}) {
  return (
    <div className="armada-touch-preset-block">
      <div className="armada-touch-preset-heading" id="armada-touch-preset-label">
        Layout Preset
      </div>
      <Focusable
        className="armada-touch-preset-grid"
        role="group"
        aria-labelledby="armada-touch-preset-label"
      >
        {LAYOUT_PRESETS.map((preset) => {
          const selected = value === preset.id;
          return (
            <Focusable
              key={preset.id}
              onActivate={() => {
                if (!disabled) onChange(preset.id);
              }}
            >
              <button
                type="button"
                className="armada-touch-preset-btn"
                aria-pressed={selected}
                disabled={disabled}
                onClick={() => onChange(preset.id)}
              >
                <span className="armada-touch-preset-title">{preset.title}</span>
                <span className="armada-touch-preset-tag">{preset.tag}</span>
              </button>
            </Focusable>
          );
        })}
      </Focusable>
      <p className="armada-touch-preset-summary">{presetSummary(value)}</p>
    </div>
  );
}
