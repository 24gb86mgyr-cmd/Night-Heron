import { priceFor, signed } from '../lib/time';
import type { Quote } from '../lib/types';

const VISIBLE_ROWS = 5;

export interface Flash {
  id: number;
  label: string;
  dir: 'bull' | 'bear';
}

interface Props {
  quotes: Quote[];
  activeSymbol: string | null;
  scroll: number;
  status: string;
  lastOkAt: number | null;
  now: number;
  flash: Flash | null;
  onSelect: (sym: string) => void;
}

function statusText(status: string) {
  if (status === 'live') return 'feed ok';
  if (status === 'stale') return 'feed stale';
  if (status === 'error') return 'feed error';
  return 'connecting';
}

/**
 * The physical Cardputer readout, rendered at 2× so it can sit next to real
 * data. Same columns as the firmware: symbol, momentum, price, change.
 */
export function DeviceScreen({ quotes, activeSymbol, scroll, status, lastOkAt, now, flash, onSelect }: Props) {
  const maxTop = Math.max(0, quotes.length - VISIBLE_ROWS);
  const top = Math.min(scroll, maxTop);
  const rows = quotes.slice(top, top + VISIBLE_ROWS);
  const peak = Math.max(...quotes.map((q) => Math.abs(q.velocity)), 1);
  const age = lastOkAt ? Math.max(0, Math.round((now - lastOkAt) / 1000)) : null;

  return (
    <div className="device">
      <div className="device-screen">
        <div className="d-head">
          <span className="d-title">
            <i className="d-led" /> SQUAWK BOX
          </span>
          <span className="d-range num">
            {quotes.length ? `${top + 1}-${top + rows.length}/${quotes.length}` : '0/0'}
          </span>
        </div>

        <div className="d-body">
          {rows.length === 0 && <div className="d-empty">waiting for first tick…</div>}
          {rows.map((q) => {
            const tone = q.velocity > 0 ? 'up' : q.velocity < 0 ? 'down' : 'flat';
            const width = Math.min(100, (Math.abs(q.velocity) / peak) * 100);
            return (
              <button
                key={q.sym}
                type="button"
                className={`d-row ${q.sym === activeSymbol ? 'is-active' : ''}`}
                onClick={() => onSelect(q.sym)}
              >
                <span className="d-sym">{q.sym}</span>
                <span className="d-meter">
                  <i className={tone} style={{ width: `${width}%` }} />
                </span>
                <span className={`d-price num ${tone}`}>{priceFor(q.price)}</span>
                <span className={`d-pct num ${tone}`}>{signed(q.changePct)}%</span>
              </button>
            );
          })}
        </div>

        <div className="d-foot">
          <span className={`d-status ${status}`}>{statusText(status)}</span>
          <span className="num">{age === null ? 'upd --' : `upd ${age}s`}</span>
          <span className="num">{quotes.length} sym</span>
        </div>

        {flash && (
          <div key={flash.id} className={`d-flash ${flash.dir}`}>
            {flash.label}
          </div>
        )}
      </div>

      <div className="device-keys">
        <span className="key">;</span>
        <span className="key">.</span>
        <span className="key">,</span>
        <span className="key">/</span>
        <span className="key">r</span>
        <span className="key-note">scroll · page · refresh</span>
      </div>
    </div>
  );
}
