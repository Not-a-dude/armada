const color = (name: string, fallback: string, native?: string) =>
  `var(--armada-touch-${name}, ${native ? `var(--${native}, ${fallback})` : fallback})`;

export const theme = {
  accent: color("accent", "#5cc8ff", "gpColor-Blue"),
  accentSurface: color("accent-surface", "rgba(92, 200, 255, 0.16)"),
  canvas: "var(--armada-touch-canvas, var(--gpBackground-DarkSofter, #0d141c))",
  surface: color("surface", "#16202c"),
  surfaceHover: color("surface-hover", "#1d2a3a"),
  border: color("border", "#6e7f91"),
  separator: color("separator", "rgba(255, 255, 255, 0.10)"),
  text: color("text", "#ffffff", "gpColor-White"),
  supportingText: color("supporting-text", "#b5bec9"),
  errorBg: color("error-bg", "#261419"),
  errorBorder: color("error-border", "#b84a58"),
  errorText: color("error-text", "#ff8f8f"),
  okBg: color("ok-bg", "#122417"),
  okText: color("ok-text", "#7ee068"),
  disabledOpacity: "0.55",
  radiusCard: "6px",
  radiusControl: "4px",
  spaceXs: "0.25rem",
  spaceSm: "0.5rem",
  spaceMd: "0.75rem",
  spaceLg: "1rem",
  motionFast: "140ms cubic-bezier(0.2, 0, 0, 1)",
};
