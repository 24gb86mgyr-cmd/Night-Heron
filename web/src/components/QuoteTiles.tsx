import { priceFor, signed } from '../lib/time';
import type { Quote } from '../lib/types';
import { Sparkline, VelocityPill } from './Signals';

interface Props {
  quotes: Quote[];
  activeSymbol: string | null;
  onSelect: (sym: string) => void;
}

function signalLabel(q: Quote) {
  if (q.trend === 'bull') return { label: 'RUSH', tone: 'bull' };
  if (q.trend === 'bear') return { label: 'DUMP', tone: 'bear' };
  if (q.pending === 'bull') return { label: 'BREAK ↑', tone: 'armed-bull' };
  if (q.pending === 'bear') return { label: 'BREAK ↓', tone: 'armed-bear' };
  return { label: 'CHOP', tone: 'chop' };
}

export function QuoteTiles({ quotes, activeSymbol, onSelect }: Props) {
  return (
    <div className="tiles">
      {quotes.map((q) => {
        const signal = signalLabel(q);
        const up = q.velocity >= 0;
        return (
          <button
            key={q.sym}
            type="button"
            className={`tile ${q.sym === activeSymbol ? 'is-active' : ''} ${signal.tone}`}
            onClick={() => onSelect(q.sym)}
            aria-pressed={q.sym === activeSymbol}
          >
            <span className="tile-head">
              <span className="tile-sym">{q.sym}</span>
              <span className={`tag ${signal.tone}`}>{signal.label}</span>
            </span>
            <span className="tile-price num">{priceFor(q.price)}</span>
            <span className="tile-row">
              <span className={`num ${q.changePct >= 0 ? 'up' : 'down'}`}>
                {signed(q.changePct)}%
              </span>
              <VelocityPill velocity={q.velocity} muted />
            </span>
            <Sparkline values={q.spark} up={up} />
          </button>
        );
      })}
      {quotes.length === 0 && <div className="tiles-empty">No symbols yet — waiting on the feed.</div>}
    </div>
  );
}
