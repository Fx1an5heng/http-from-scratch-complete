import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { App } from '@/App';
import { applyPreferencesToDocument, loadStoredPreferences } from '@/hooks/usePreferences';
import '@/styles/globals.css';

// Apply saved theme and font scale synchronously before first React paint (CSP-safe: external JS, no inline script).
applyPreferencesToDocument(loadStoredPreferences());

const rootElement = document.getElementById('root');
if (!rootElement) {
  throw new Error('Root mount element #root not found');
}

createRoot(rootElement).render(
  <StrictMode>
    <App />
  </StrictMode>,
);
