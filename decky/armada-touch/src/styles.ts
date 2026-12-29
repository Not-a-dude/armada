import { classMap } from "@decky/ui";
import { theme } from "./theme";

const sectionStyles = classMap
  .filter((classes) => classes.PanelSection && classes.PanelSectionTitle)
  .map((classes) => `
    .armada-touch-root .${classes.PanelSection} {
      margin-block-end: 0;
    }
    .armada-touch-root .${classes.PanelSection} ~ .${classes.PanelSection}:has(> .${classes.PanelSectionTitle}) {
      border-block-start: 2px solid ${theme.separator};
      padding-block-start: ${theme.spaceLg};
    }
  `).join("");

const descriptionStyles = classMap
  .filter((classes) => classes.FieldDescription)
  .map((classes) => `
    .armada-touch-root .${classes.FieldDescription} {
      color: ${theme.supportingText};
    }
  `).join("");

export const styles = `
  .armada-touch-root {
    box-sizing: border-box;
    width: 100%;
    max-width: 100%;
    min-width: 0;
    color: ${theme.text};
    padding-block-end: ${theme.spaceMd};
  }
  .armada-touch-root :is(button, [role="button"], select, summary):not(:disabled, [aria-disabled="true"]) {
    cursor: pointer;
  }
  .armada-touch-root :is(button:disabled, [aria-disabled="true"]) {
    cursor: not-allowed;
    opacity: ${theme.disabledOpacity};
  }
  .armada-touch-root :is(button, [role="button"]):focus-visible,
  .armada-touch-root .gpfocus:is(button, [role="button"]) {
    outline: 2px solid ${theme.accent};
    outline-offset: 2px;
  }
  ${sectionStyles}
  ${descriptionStyles}

  .armada-touch-slider-label {
    display: flex;
    flex: 1;
    min-inline-size: 0;
    align-items: baseline;
    justify-content: space-between;
    gap: ${theme.spaceSm};
  }
  .armada-touch-slider-value {
    flex: none;
    min-inline-size: 4.5ch;
    text-align: end;
    white-space: nowrap;
    font-variant-numeric: tabular-nums;
    color: ${theme.text};
  }

  .armada-touch-preset-block {
    margin-block: ${theme.spaceSm} ${theme.spaceMd};
  }
  .armada-touch-preset-heading {
    font-size: 0.875rem;
    font-weight: 600;
    color: ${theme.text};
    margin: 0 0 ${theme.spaceSm};
  }
  .armada-touch-preset-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: ${theme.spaceSm};
  }
  .armada-touch-preset-btn {
    box-sizing: border-box;
    appearance: none;
    display: flex;
    flex-direction: column;
    align-items: flex-start;
    justify-content: center;
    gap: 2px;
    min-block-size: 48px;
    width: 100%;
    padding: ${theme.spaceSm} ${theme.spaceMd};
    border-radius: ${theme.radiusCard};
    border: 1.5px solid ${theme.border};
    background: ${theme.surface};
    color: ${theme.text};
    text-align: start;
    font-family: inherit;
  }
  .armada-touch-preset-btn:hover:not(:disabled) {
    background: ${theme.surfaceHover};
  }
  .armada-touch-preset-btn[aria-pressed="true"] {
    background: ${theme.accentSurface};
    border-color: ${theme.accent};
    box-shadow: inset 0 0 0 1px ${theme.accent};
  }
  .armada-touch-preset-title {
    font-size: 0.875rem;
    font-weight: 600;
    line-height: 1.25;
  }
  .armada-touch-preset-tag {
    font-size: 0.75rem;
    line-height: 1.25;
    color: ${theme.supportingText};
  }
  .armada-touch-preset-summary {
    margin: ${theme.spaceSm} 0 0;
    font-size: 0.78rem;
    line-height: 1.35;
    color: ${theme.supportingText};
  }

  .armada-touch-banner {
    box-sizing: border-box;
    border-radius: ${theme.radiusCard};
    padding: ${theme.spaceMd};
    margin-block-end: ${theme.spaceSm};
    border: 1.5px solid ${theme.errorBorder};
    background: ${theme.errorBg};
    color: ${theme.errorText};
  }
  .armada-touch-banner-title {
    margin: 0 0 ${theme.spaceXs};
    font-size: 0.875rem;
    font-weight: 600;
  }
  .armada-touch-banner-body {
    margin: 0;
    font-size: 0.8rem;
    line-height: 1.4;
  }

  .armada-touch-inline-status {
    display: inline-block;
    margin-block-start: ${theme.spaceXs};
    padding: 2px ${theme.spaceSm};
    border-radius: ${theme.radiusControl};
    background: ${theme.okBg};
    color: ${theme.okText};
    font-size: 0.75rem;
    font-weight: 600;
  }

  .armada-touch-disclosure-btn {
    box-sizing: border-box;
    appearance: none;
    display: flex;
    align-items: center;
    justify-content: space-between;
    width: 100%;
    min-block-size: 44px;
    padding: ${theme.spaceSm} ${theme.spaceMd};
    border-radius: ${theme.radiusControl};
    border: 1.5px solid ${theme.border};
    background: ${theme.surface};
    color: ${theme.text};
    font-family: inherit;
    font-size: 0.875rem;
    font-weight: 600;
  }
  .armada-touch-disclosure-btn:hover {
    background: ${theme.surfaceHover};
  }
  .armada-touch-advanced-panel {
    margin-block-start: ${theme.spaceSm};
  }
  .armada-touch-tabular {
    font-variant-numeric: tabular-nums;
  }

  .armada-touch-skeleton {
    display: flex;
    flex-direction: column;
    gap: ${theme.spaceMd};
    padding: ${theme.spaceSm} 0;
  }
  .armada-touch-skeleton-label {
    font-size: 0.8125rem;
    color: ${theme.supportingText};
    margin: 0;
  }
  .armada-touch-skeleton-row {
    height: 44px;
    border-radius: ${theme.radiusCard};
    background: ${theme.surface};
  }
  .armada-touch-skeleton-grid {
    display: grid;
    grid-template-columns: repeat(2, minmax(0, 1fr));
    gap: ${theme.spaceSm};
  }
  .armada-touch-skeleton-tile {
    height: 52px;
    border-radius: ${theme.radiusCard};
    background: ${theme.surface};
  }

  @media (prefers-reduced-motion: no-preference) {
    .armada-touch-preset-btn,
    .armada-touch-disclosure-btn {
      transition: background-color ${theme.motionFast}, border-color ${theme.motionFast}, transform ${theme.motionFast};
    }
    .armada-touch-preset-btn:active:not(:disabled),
    .armada-touch-disclosure-btn:active:not(:disabled) {
      transform: scale(0.98);
    }
  }
`;
