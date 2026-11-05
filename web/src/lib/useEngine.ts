import { useCallback, useEffect, useState } from 'react';

import type { EngineState } from './types';

/**
 * Polls the signal engine and keeps the last good snapshot on screen.
 * Each effect instance owns its own cancel flag so a remount (React StrictMode)
 * can never leave a second polling loop running.
 */
export function useEngine(intervalMs = 2000) {
  const [state, setState] = useState<EngineState | null>(null);
  const [error, setError] = useState<string | null>(null);
  const [tick, setTick] = useState(0);

  useEffect(() => {
    let cancelled = false;
    let timer = 0;

    const load = async () => {
      try {
        const res = await fetch('/api/state', { cache: 'no-store' });
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        const json = (await res.json()) as EngineState;
        if (cancelled) return;
        setState(json);
        setError(null);
      } catch (err) {
        if (cancelled) return;
        setError(err instanceof Error ? err.message : String(err));
      }
      if (!cancelled) timer = window.setTimeout(load, intervalMs);
    };

    load();
    return () => {
      cancelled = true;
      window.clearTimeout(timer);
    };
  }, [intervalMs, tick]);

  const refresh = useCallback(() => setTick((n) => n + 1), []);

  return { state, error, refresh };
}

/** Pushes a settings patch to the engine. */
export async function patchSettings(patch: Record<string, unknown>) {
  await fetch('/api/settings', {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify(patch),
  });
}
