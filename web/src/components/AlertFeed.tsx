import { clockOf, priceFor } from '../lib/time';
import type { Alert, AlertKind } from '../lib/types';

const TAG: Record<AlertKind, string> = {
  break: 'BREAK',
  buy: 'BUY',
  sell: 'SELL',
  end: 'END',
  close: 'FILL',
  info: 'INFO',
  warn: 'WARN',
};

export function AlertFeed({ alerts }: { alerts: Alert[] }) {
  return (
    <section className="panel feed-panel">
      <header className="panel-head">
        <span className="eyebrow">Squawk log</span>
        <span className="panel-meta num">{alerts.length}</span>
      </header>

      {alerts.length === 0 ? (
        <p className="feed-empty">Quiet tape. Signals land here as soon as momentum confirms.</p>
      ) : (
        <ul className="feed">
          {alerts.map((a) => (
            <li key={a.id} className={`feed-row ${a.kind}`}>
              <span className="feed-time num">{clockOf(a.at)}</span>
              <span className={`feed-tag ${a.kind}`}>{TAG[a.kind] ?? a.kind}</span>
              <span className="feed-sym">{a.symbol}</span>
              <span className="feed-msg">{a.message}</span>
              {a.price ? <span className="feed-price num">{priceFor(a.price)}</span> : <span />}
            </li>
          ))}
        </ul>
      )}
    </section>
  );
}
