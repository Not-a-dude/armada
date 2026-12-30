import { definePlugin } from "@decky/api";
import { Content } from "./Content";

export default definePlugin(() => {
  return {
    name: "Armada Touch",
    content: <Content />,
    icon: (
      <svg
        xmlns="http://www.w3.org/2000/svg"
        width="24"
        height="24"
        viewBox="0 0 24 24"
        fill="none"
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
        aria-hidden="true"
      >
        <rect x="2" y="6" width="20" height="12" rx="4" />
        <path d="M7 12h4" />
        <path d="M9 10v4" />
        <circle cx="15.5" cy="11" r="1" fill="currentColor" />
        <circle cx="17.5" cy="13" r="1" fill="currentColor" />
      </svg>
    ),
  };
});
