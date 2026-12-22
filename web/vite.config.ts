import { defineConfig } from "vite";

// Multi-page app: one HTML entry per page. Add new pages to `input`.
export default defineConfig({
  build: {
    target: "es2022",
    rollupOptions: {
      input: {
        pipeline: new URL("./index.html", import.meta.url).pathname,
        single: new URL("./single.html", import.meta.url).pathname,
        chart: new URL("./chart.html", import.meta.url).pathname,
        muldiv: new URL("./muldiv.html", import.meta.url).pathname,
        probe: new URL("./decoder.html", import.meta.url).pathname,
      },
    },
  },
});
