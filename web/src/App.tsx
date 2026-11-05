import { useCallback, useEffect, useRef, useState } from 'react';

import { AlertFeed } from './components/AlertFeed';
import { ControlPanel } from './components/ControlPanel';
import { DeviceScreen, type Flash } from './components/DeviceScreen';
import { PaperPanel } from './components/PaperPanel';
import { QuoteTiles } from './components/QuoteTiles';
import { TopBar } from './components/TopBar';
import { VelocityChart } from './components/VelocityChart';
import { playAlert } from './lib/audio';
import { useNow } from './lib/time';
import { patchSettings, useEngine } from './lib/useEngine';

const ROWS = 5;

export default function App() {
  const { state, error, refresh } = useEngine();
  const [scroll, setScroll] = useState(0);
  const [audioOn, setAudioOn] = useState(false);
  const [chopDraft, setChopDraft] = useState<number | null>(null);
  const [flash, setFlash] = useState<Flash | null>(null);

  const now = useNow();
  const online = !error && Boolean(state);
  const chop = chopDraft ?? state?.settings.chopLimit ?? 1.5;
  const quotes = state?.quotes ?? [];
  const activeSymbol = state?.settings.activeSymbol ?? quotes[0]?.sym ?? null;
  const activeQuote = quotes.find((q) => q.sym === activeSymbol) ?? null;
  const newest = state?.alerts[0] ?? null;

  // ------------------------------------------------------------ selection
  const selectSymbol = useCallback((sym: string) => {
    void patchSettings({ activeSymbol: sym });
  }, []);

  // --------------------------------------------------------------- scroll
  const scrollBy = useCallback(
    (delta: number) => {
      setScroll((prev) => {
        const maxTop = Math.max(0, quotes.length - ROWS);
        return Math.min(maxTop, Math.max(0, prev + delta));
      });
    },
    [quotes.length],
  );

  useEffect(() => {
    setScroll((prev) => Math.min(prev, Math.max(0, quotes.length - ROWS)));
  }, [quotes.length]);

  // Mirror the firmware keyboard: ; . page with , / and r forces a refresh.
  useEffect(() => {
    const onKey = (event: KeyboardEvent) => {
      const target = event.target as HTMLElement | null;
      if (target && /^(INPUT|TEXTAREA|SELECT)$/.test(target.tagName)) return;
      switch (event.key) {
        case ';':
          scrollBy(-1);
          break;
        case '.':
          scrollBy(1);
          break;
        case ',':
          scrollBy(-ROWS);
          break;
        case '/':
          scrollBy(ROWS);
          break;
        case 'r':
        case 'R':
          refresh();
          break;
        default:
          return;
      }
      event.preventDefault();
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [scrollBy, refresh]);

  // ---------------------------------------------------------------- chop
  useEffect(() => {
    if (chopDraft === null) return;
    const id = window.setTimeout(() => {
      void patchSettings({ chopLimit: chopDraft });
    }, 250);
    return () => window.clearTimeout(id);
  }, [chopDraft]);

  useEffect(() => {
    if (state && chopDraft !== null && Math.abs(state.settings.chopLimit - chopDraft) < 0.001) {
      setChopDraft(null);
    }
  }, [state, chopDraft]);

  // --------------------------------------------------------------- audio
  const lastAlertId = useRef(0);
  useEffect(() => {
    if (!newest) return;
    if (lastAlertId.current === 0) {
      lastAlertId.current = newest.id;
      return;
    }
    if (newest.id === lastAlertId.current) return;
    lastAlertId.current = newest.id;
    if (!audioOn) return;
    if (Date.now() - newest.at < 6000) playAlert(newest.kind);
  }, [newest, audioOn]);

  // --------------------------------------------------------- flash alert
  const newestId = newest?.id ?? 0;
  useEffect(() => {
    const alert = state?.alerts[0];
    if (!alert || (alert.kind !== 'buy' && alert.kind !== 'sell')) return;
    setFlash({
      id: alert.id,
      label: `${alert.kind === 'buy' ? 'BUY' : 'SELL'} ${alert.symbol}`,
      dir: alert.dir ?? (alert.kind === 'buy' ? 'bull' : 'bear'),
    });
    const id = window.setTimeout(() => setFlash(null), 1900);
    return () => window.clearTimeout(id);
  }, [newestId]);

  const toggleAudio = () => {
    setAudioOn((prev) => {
      if (!prev && newest) lastAlertId.current = newest.id;
      return !prev;
    });
  };

  return (
    <div className="app">
      <TopBar state={state} online={online} audioOn={audioOn} onToggleAudio={toggleAudio} />

      {!state && !error && (
        <div className="boot-banner">
          <span className="boot-dot" />
          Opening the desk — first ticks are loading.
        </div>
      )}
      {error && (
        <div className="boot-banner error">
          Signal engine unreachable ({error}). Retrying…
        </div>
      )}

      <main className="board">
        <div className="board-left">
          <section className="panel device-panel">
            <header className="panel-head">
              <span className="eyebrow">Device readout</span>
              <span className="panel-meta">240 × 135 · 2×</span>
            </header>
            <DeviceScreen
              quotes={quotes}
              activeSymbol={activeSymbol}
              scroll={scroll}
              status={state?.feed.status ?? 'booting'}
              lastOkAt={state?.feed.lastOkAt ?? null}
              now={now.getTime()}
              flash={flash}
              onSelect={selectSymbol}
            />
          </section>

          <ControlPanel
            chop={chop}
            onChop={setChopDraft}
            state={state}
            online={online}
            audioOn={audioOn}
            onToggleAudio={toggleAudio}
          />
        </div>

        <div className="board-right">
          <QuoteTiles quotes={quotes} activeSymbol={activeSymbol} onSelect={selectSymbol} />

          <VelocityChart
            quote={activeQuote}
            series={state?.series ?? []}
            chop={chop}
            alerts={state?.alerts ?? []}
          />

          <div className="board-split">
            {state ? <PaperPanel paper={state.paper} /> : <section className="panel" />}
            <AlertFeed alerts={state?.alerts ?? []} />
          </div>
        </div>
      </main>

      <footer className="app-foot">
        <span>
          Squawk Box · dual-EMA momentum · <span className="num">; .</span> scroll ·{' '}
          <span className="num">, /</span> page · <span className="num">r</span> refresh
        </span>
        <span className="num app-foot-feed">
          {state
            ? `last tick ${state.feed.lastOkAt ? new Date(state.feed.lastOkAt).toLocaleTimeString('en-US', { hour12: false }) : '—'}`
            : 'booting'}
        </span>
      </footer>
    </div>
  );
}
