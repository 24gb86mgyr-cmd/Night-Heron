import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// In the Base44 sandbox the preview is proxied through a rotating host, and the
// browser sends that public origin. Extend the allowlist only in preview mode so
// normal `npm run dev` keeps Vite's default host checking.
const sandboxDomain = process.env.BASE44_SANDBOX_HOST_DOMAIN;
const allowedHosts =
  process.env.BASE44_PREVIEW_MODE === '1' && sandboxDomain ? [`.${sandboxDomain}`] : undefined;

const apiTarget = process.env.API_TARGET || 'http://127.0.0.1:8000';

export default defineConfig({
  plugins: [react()],
  server: {
    host: '0.0.0.0',
    port: Number(process.env.PORT || 5173),
    strictPort: true,
    allowedHosts,
    // Single origin: the dashboard calls /api on the dev server, which forwards
    // to the signal engine. Keeps cookies/CORS out of the picture.
    proxy: {
      '/api': { target: apiTarget, changeOrigin: true },
    },
  },
});
