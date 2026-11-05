import { etClock, marketPhase, PHASE_LABEL, useNow } from '../lib/time';
import type { EngineState } from '../lib/types';

interface Props {
  state: EngineState | null;
  online: boolean;
  audioOn: boolean;
  onToggleAudio: () => void;
}

const FEED_LABEL: Record<string, string> = {
  live: 'Live feed',
  stale: 'Feed stale',
  error: 'Feed down',
  booting: 'Connecting',
};

export function TopBar({ state, online, audioOn, onToggleAudio }: Props) {
  const now = useNow();
  const phase = marketPhase(now);
  const status = !state ? 'booting' : online ? state.feed.status : 'error';

  return (
    <header className="topbar">
      <div className="brand">
        <span className="brand-mark" aria-hidden="true">
          <svg viewBox="0 0 24 24" fill="none">
            <path d="M3 16l4-6 4 4 4-8 4 10" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round" />
          </svg>
        </span>
        <span className="brand-word">
          SQUAWK<span className="brand-word-alt">BOX</span>
        </span>
        <span className="brand-sub">momentum desk</span>
      </div>

      <div className="topbar-right">
        <span className={`pill feed ${status}`}>
          <i className="pill-dot" />
          {FEED_LABEL[status] ?? status}
        </span>
        <span className={`pill market ${phase}`}>
          <i className="pill-dot" />
          {PHASE_LABEL[phase]}
        </span>
        <span className="clock num">
          {etClock(now)}
          <em>ET</em>
        </span>
        <button
          type="button"
          className={`icon-btn ${audioOn ? 'is-on' : ''}`}
          onClick={onToggleAudio}
          aria-pressed={audioOn}
          title={audioOn ? 'Mute alerts' : 'Unmute alerts'}
        >
          {audioOn ? (
            <svg viewBox="0 0 24 24" aria-hidden="true">
              <path d="M4 9v6h4l5 4V5L8 9H4z" fill="currentColor" />
              <path d="M16 8.5a5 5 0 010 7M18.5 6a8.5 8.5 0 010 12" stroke="currentColor" strokeWidth="1.8" fill="none" strokeLinecap="round" />
            </svg>
          ) : (
            <svg viewBox="0 0 24 24" aria-hidden="true">
              <path d="M4 9v6h4l5 4V5L8 9H4z" fill="currentColor" />
              <path d="M16.5 9.5l5 5M21.5 9.5l-5 5" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" />
            </svg>
          )}
          <span>{audioOn ? 'Sound on' : 'Muted'}</span>
        </button>
      </div>
    </header>
  );
}
