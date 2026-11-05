import { priceFor, signed } from '../lib/time';
import type { Alert, Quote, Sample } from '../lib/types';

interface Props {
  quote: Quote | null;
  series: Sample[];
  chop: number;
  alerts: Alert[];
}

const W = 760;
const H = 236;
const PAD_TOP = 16;
const PAD_BOTTOM = 16;
const PAD_LEFT = 10;
const PAD_RIGHT = 58;

export function VelocityChart({ quote, series, chop, alerts }: Props) {
  const innerW = W - PAD_LEFT - PAD_RIGHT;
  const innerH = H - PAD_TOP - PAD_BOTTOM;
  const mid = PAD_TOP + innerH / 2;

  const values = series.map((s) => s.v);
  const maxAbs = Math.max(chop * 2.4, ...values.map(Math.abs), 0.8);

  const yOf = (v: number) => mid - (v / maxAbs) * (innerH / 2);
  const xOf = (i: number) => PAD_LEFT + (series.length <= 1 ? innerW / 2 : (i / (series.length - 1)) * innerW);

  const t0 = series[0]?.t ?? 0;
  const t1 = series[series.length - 1]?.t ?? 0;
  const xOfTime = (t: number) => {
    if (t1 <= t0) return PAD_LEFT + innerW;
    const ratio = Math.min(1, Math.max(0, (t - t0) / (t1 - t0)));
    return PAD_LEFT + ratio * innerW;
  };

  const line = series.map((s, i) => `${i ? 'L' : 'M'}${xOf(i).toFixed(1)},${yOf(s.v).toFixed(1)}`).join(' ');
  const area = series.length
    ? `${line} L${xOf(series.length - 1).toFixed(1)},${mid} L${xOf(0).toFixed(1)},${mid} Z`
    : '';

  const up = (quote?.velocity ?? 0) >= 0;
  const markers = alerts
    .filter((a) => a.kind === 'buy' || a.kind === 'sell')
    .filter((a) => a.at >= t0 && a.at <= t1 + 1000)
    .slice(0, 8);

  const last = series[series.length - 1];

  return (
    <section className="panel chart-panel">
      <header className="panel-head">
        <div className="chart-title">
          <span className="eyebrow">Velocity · EMA 4 / 12</span>
          <strong className="chart-symbol">{quote?.sym ?? '—'}</strong>
        </div>
        <div className="chart-readout">
          <span className="chart-price num">{quote ? priceFor(quote.price) : '—'}</span>
          <span className={`num ${up ? 'up' : 'down'}`}>{quote ? `${signed(quote.changePct)}%` : ''}</span>
        </div>
      </header>

      <div className="chart-body">
        <svg viewBox={`0 0 ${W} ${H}`} className="chart" role="img" aria-label={`Velocity for ${quote?.sym ?? 'symbol'}`}>
          <defs>
            <linearGradient id="velUp" x1="0" y1="0" x2="0" y2="1">
              <stop offset="0%" stopColor="#2ee6a8" stopOpacity="0.35" />
              <stop offset="100%" stopColor="#2ee6a8" stopOpacity="0" />
            </linearGradient>
            <linearGradient id="velDown" x1="0" y1="1" x2="0" y2="0">
              <stop offset="0%" stopColor="#ff4f6e" stopOpacity="0.35" />
              <stop offset="100%" stopColor="#ff4f6e" stopOpacity="0" />
            </linearGradient>
          </defs>

          {/* chop band — inside it there is no signal */}
          <rect
            x={PAD_LEFT}
            y={yOf(chop)}
            width={innerW}
            height={Math.max(2, yOf(-chop) - yOf(chop))}
            className="chop-band"
          />
          <line x1={PAD_LEFT} y1={mid} x2={PAD_LEFT + innerW} y2={mid} className="chart-zero" />
          <line x1={PAD_LEFT} y1={yOf(chop)} x2={PAD_LEFT + innerW} y2={yOf(chop)} className="chart-band-edge" />
          <line x1={PAD_LEFT} y1={yOf(-chop)} x2={PAD_LEFT + innerW} y2={yOf(-chop)} className="chart-band-edge" />

          {area && <path d={area} fill={up ? 'url(#velUp)' : 'url(#velDown)'} />}
          {line && <path d={line} className={`chart-line ${up ? 'up' : 'down'}`} />}

          {markers.map((a) => {
            const v = a.velocity ?? 0;
            return (
              <g key={a.id} className={`marker ${a.kind}`}>
                <line x1={xOfTime(a.at)} y1={PAD_TOP} x2={xOfTime(a.at)} y2={H - PAD_BOTTOM} />
                <circle cx={xOfTime(a.at)} cy={yOf(v)} r="4" />
              </g>
            );
          })}

          {last && (
            <g className={`last-dot ${up ? 'up' : 'down'}`}>
              <circle cx={xOf(series.length - 1)} cy={yOf(last.v)} r="9" className="halo" />
              <circle cx={xOf(series.length - 1)} cy={yOf(last.v)} r="3.5" />
            </g>
          )}

          <text x={W - PAD_RIGHT + 10} y={yOf(chop) + 4} className="axis axis-bull">
            +{chop.toFixed(1)}
          </text>
          <text x={W - PAD_RIGHT + 10} y={mid + 4} className="axis">
            0
          </text>
          <text x={W - PAD_RIGHT + 10} y={yOf(-chop) + 4} className="axis axis-bear">
            −{chop.toFixed(1)}
          </text>
        </svg>

        {series.length < 3 && (
          <div className="chart-empty">
            <span className="chart-empty-bars">
              <i />
              <i />
              <i />
            </span>
            Warming up — the engine needs a few ticks before momentum is readable.
          </div>
        )}

        <footer className="chart-foot">
          <span className="legend chop">
            <i /> chop band ±{chop.toFixed(1)} bps
          </span>
          <span className="legend bull">
            <i /> rush / buy
          </span>
          <span className="legend bear">
            <i /> dump / sell
          </span>
          <span className="chart-count num">{series.length} ticks</span>
        </footer>
      </div>
    </section>
  );
}
