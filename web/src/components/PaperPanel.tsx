import { money, priceFor } from '../lib/time';
import type { Paper } from '../lib/types';
import { Pnl } from './Signals';

export function PaperPanel({ paper }: { paper: Paper }) {
  const position = paper.position;
  const winRate = paper.trades ? Math.round((paper.wins / paper.trades) * 100) : null;

  return (
    <section className="panel paper-panel">
      <header className="panel-head">
        <span className="eyebrow">Paper account</span>
        <span className="panel-meta num">${money(paper.notional, 0)} start</span>
      </header>

      <div className="paper-equity">
        <span className="eyebrow">Equity</span>
        <strong className="num equity">${money(paper.equity)}</strong>
        <span className={`num equity-delta ${paper.closedPnl + paper.openPnl >= 0 ? 'up' : 'down'}`}>
          {paper.closedPnl + paper.openPnl >= 0 ? '+' : '−'}$
          {money(Math.abs(paper.closedPnl + paper.openPnl))} total
        </span>
      </div>

      <dl className="stat-grid">
        <div>
          <dt>Closed P&amp;L</dt>
          <dd>
            <Pnl value={paper.closedPnl} />
          </dd>
        </div>
        <div>
          <dt>Open P&amp;L</dt>
          <dd>
            <Pnl value={paper.openPnl} />
          </dd>
        </div>
        <div>
          <dt>Trades</dt>
          <dd className="num">{paper.trades}</dd>
        </div>
        <div>
          <dt>Win rate</dt>
          <dd className="num">{winRate === null ? '—' : `${winRate}%`}</dd>
        </div>
      </dl>

      {position ? (
        <div className={`position ${position.side}`}>
          <div className="position-head">
            <span className={`side ${position.side}`}>{position.side === 'long' ? 'LONG' : 'SHORT'}</span>
            <strong>{position.symbol}</strong>
            <Pnl value={position.openPnl} className="position-pnl" />
          </div>
          <div className="position-body num">
            <span>
              <em>entry</em>
              {priceFor(position.entryPrice)}
            </span>
            <span>
              <em>mark</em>
              {priceFor(position.mark)}
            </span>
            <span>
              <em>qty</em>
              {position.qty.toFixed(2)}
            </span>
          </div>
        </div>
      ) : (
        <div className="position flat">
          <span className="flat-dot" />
          Flat — waiting for a two-step confluence before it takes a side.
        </div>
      )}
    </section>
  );
}
