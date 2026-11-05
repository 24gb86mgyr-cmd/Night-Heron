import type { EngineState } from '../lib/types';

interface Props {
  chop: number;
  onChop: (value: number) => void;
  state: EngineState | null;
  online: boolean;
  audioOn: boolean;
  onToggleAudio: () => void;
}

const PRESETS = [1, 1.5, 2.5];

export function ControlPanel({ chop, onChop, state, online, audioOn, onToggleAudio }: Props) {
  const polls = state?.feed.polls ?? 0;
  const interval = state ? state.sampleInterval / 1000 : 0;

  return (
    <section className="panel controls">
      <header className="panel-head">
        <span className="eyebrow">Signal tuning</span>
        <span className="panel-meta num">{interval ? `${interval}s poll` : '—'}</span>
      </header>

      <div className="control-block">
        <div className="control-line">
          <label htmlFor="chop">Chop limit</label>
          <output className="num">{chop.toFixed(1)} bps</output>
        </div>
        <input
          id="chop"
          type="range"
          min={0.2}
          max={6}
          step={0.1}
          value={chop}
          onChange={(e) => onChop(Number(e.target.value))}
        />
        <div className="presets">
          {PRESETS.map((v) => (
            <button
              key={v}
              type="button"
              className={Math.abs(chop - v) < 0.05 ? 'is-active' : ''}
              onClick={() => onChop(v)}
            >
              {v.toFixed(1)}
            </button>
          ))}
          <span className="preset-note">wider band = fewer, cleaner signals</span>
        </div>
      </div>

      <div className="control-block">
        <button type="button" className={`toggle ${audioOn ? 'is-on' : ''}`} onClick={onToggleAudio}>
          <span className="toggle-track">
            <i />
          </span>
          Audible squawk
        </button>
        <p className="control-hint">
          Two-step confluence: a break of the band arms the tape, a 20% velocity surge inside 15s
          fires the signal.
        </p>
      </div>

      <dl className="meta-list">
        <div>
          <dt>Feed</dt>
          <dd className={online ? 'up' : 'down'}>{online ? 'reachable' : 'unreachable'}</dd>
        </div>
        <div>
          <dt>Polls</dt>
          <dd className="num">{polls}</dd>
        </div>
        <div>
          <dt>Last tick</dt>
          <dd className="num">{state?.feed.lastOkAt ? new Date(state.feed.lastOkAt).toLocaleTimeString('en-US', { hour12: false }) : '—'}</dd>
        </div>
      </dl>
    </section>
  );
}
