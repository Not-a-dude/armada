import { PanelSection } from "@decky/ui";

export function LoadingSkeleton() {
  return (
    <PanelSection>
      <div className="armada-touch-skeleton" role="status" aria-live="polite" aria-busy="true">
        <p className="armada-touch-skeleton-label">Loading touch controls...</p>
        <div className="armada-touch-skeleton-row" aria-hidden="true" />
        <div className="armada-touch-skeleton-grid" aria-hidden="true">
          <div className="armada-touch-skeleton-tile" />
          <div className="armada-touch-skeleton-tile" />
          <div className="armada-touch-skeleton-tile" />
          <div className="armada-touch-skeleton-tile" />
        </div>
        <div className="armada-touch-skeleton-row" aria-hidden="true" />
        <div className="armada-touch-skeleton-row" aria-hidden="true" />
      </div>
    </PanelSection>
  );
}
