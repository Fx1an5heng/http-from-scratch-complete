import { defineConfig, loadEnv } from 'vite';
import react from '@vitejs/plugin-react';
import tailwindcss from '@tailwindcss/vite';
import path from 'node:path';

export default defineConfig(({ mode }) => {
  const env = loadEnv(mode, process.cwd(), '');
  const backendTarget = env.VITE_BACKEND_ORIGIN || 'http://127.0.0.1:8080';
  const proxySecure = env.VITE_PROXY_SECURE === 'true';

  const proxyConfig = {
    '/api': {
      target: backendTarget,
      changeOrigin: true,
      secure: proxySecure,
      configure: (proxy: import('vite').HttpProxy.Server) => {
        proxy.on('proxyReq', (proxyReq) => {
          // Replace (never duplicate) Origin so C++ HttpRequest & ApiPolicy accept proxy requests.
          proxyReq.setHeader('origin', backendTarget);
        });
        proxy.on('proxyRes', (proxyRes) => {
          const cookies = proxyRes.headers['set-cookie'];
          if (Array.isArray(cookies)) {
            proxyRes.headers['set-cookie'] = cookies.map((cookie) =>
              cookie.replace(/;\s*Secure\b/gi, ''),
            );
          }
        });
      },
    },
    '/healthz': {
      target: backendTarget,
      changeOrigin: true,
      secure: proxySecure,
    },
    '/readyz': {
      target: backendTarget,
      changeOrigin: true,
      secure: proxySecure,
    },
  };

  return {
    plugins: [react(), tailwindcss()],
    resolve: {
      alias: {
        '@': path.resolve(__dirname, 'src'),
      },
    },
    server: {
      host: '127.0.0.1',
      port: 5173,
      strictPort: false,
      proxy: proxyConfig,
    },
    preview: {
      host: '127.0.0.1',
      port: 4173,
      strictPort: false,
      proxy: proxyConfig,
    },
    build: {
      outDir: 'dist',
      emptyOutDir: true,
      // Emit single deterministic app.js + app.css + index.html so dist/
      // can be served directly via C++ WebRoutes.cpp (HTTP_WEB_ROOT=frontend/dist)
      // under strict CSP `default-src 'self'`.
      cssCodeSplit: false,
      assetsInlineLimit: 0,
      sourcemap: false,
      rollupOptions: {
        output: {
          inlineDynamicImports: true,
          entryFileNames: 'app.js',
          assetFileNames: (assetInfo) => {
            const name = assetInfo.names?.[0] ?? assetInfo.name ?? '';
            if (name.endsWith('.css')) return 'app.css';
            return 'assets/[name][extname]';
          },
        },
      },
    },
  };
});
