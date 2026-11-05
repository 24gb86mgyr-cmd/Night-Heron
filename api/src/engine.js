// Squawk Box signal engine.
//
// Prices arrive as discrete snapshots, so momentum is measured as the spread
// between a fast and a slow EMA of price, expressed in basis points ("velocity").
// A signal needs two steps of confluence: a BREAK out of the chop band, then a
// RUSH / DUMP that accelerates by RUSH_MULTIPLIER inside the confirmation
// window. Velocity falling back inside the band ends the trend and closes the
// paper position.
//
// Two rules keep the log readable: a break only arms on a fresh *crossing* of
// the band (so one move is reported once), and a trend only ends once velocity
// has settled well inside the band (so an edge-hugging value cannot flip-flop).

const SAMPLE_CAP = 240; // ~12 minutes at a 3s poll
const EMA_FAST = 4;
const EMA_SLOW = 12;
const ALPHA_FAST = 2 / (EMA_FAST + 1);
const ALPHA_SLOW = 2 / (EMA_SLOW + 1);

const BREAK_WINDOW_MS = 15_000;
const RUSH_MULTIPLIER = 1.2;
const EXIT_RATIO = 0.7; // must fall to 70% of the band before a trend is done
const WARMUP_SAMPLES = 6; // EMAs are meaningless on the first few ticks
const NOTIONAL = 10_000;
const MAX_ALERTS = 60;
const SERIES_POINTS = 120;

const round = (n, digits = 3) => Number(n.toFixed(digits));
const clamp = (n, lo, hi) => Math.min(hi, Math.max(lo, n));
const signedMoney = (n) => `${n >= 0 ? '+' : '−'}$${Math.abs(n).toFixed(2)}`;

export class Engine {
  constructor({ pollMs = 3000, chopLimit = 2 } = {}) {
    this.pollMs = pollMs;
    this.chopLimit = chopLimit;
    this.muted = true;
    this.activeSymbol = null;

    this.symbols = new Map();
    this.alerts = [];
    this.alertSeq = 0;

    this.paper = { position: null, closedPnl: 0, trades: 0, wins: 0, losses: 0 };
    this.feed = { lastOkAt: null, lastError: null, polls: 0 };
    this.introduced = false;
  }

  // ---------------------------------------------------------------- alerts
  pushAlert(kind, symbol, message, extra = {}) {
    this.alertSeq += 1;
    this.alerts.unshift({ id: this.alertSeq, at: Date.now(), kind, symbol, message, ...extra });
    if (this.alerts.length > MAX_ALERTS) this.alerts.length = MAX_ALERTS;
  }

  // ------------------------------------------------------------- ingestion
  apply(rows, now = Date.now()) {
    const seen = new Set();

    for (const row of rows) {
      seen.add(row.sym);
      let s = this.symbols.get(row.sym);

      if (!s) {
        s = {
          sym: row.sym,
          price: row.price,
          changePct: row.changePct,
          emaFast: row.price,
          emaSlow: row.price,
          velocity: 0,
          prevVelocity: 0,
          trend: 'flat',
          pending: null,
          updatedAt: now,
          samples: [],
        };
        this.symbols.set(row.sym, s);
      }

      s.prevVelocity = s.velocity;
      s.price = row.price;
      s.changePct = row.changePct;
      s.emaFast += ALPHA_FAST * (row.price - s.emaFast);
      s.emaSlow += ALPHA_SLOW * (row.price - s.emaSlow);
      s.velocity = s.emaSlow > 0 ? ((s.emaFast - s.emaSlow) / s.emaSlow) * 10_000 : 0;
      s.updatedAt = now;

      s.samples.push({ t: now, v: s.velocity, p: row.price });
      if (s.samples.length > SAMPLE_CAP) s.samples.splice(0, s.samples.length - SAMPLE_CAP);
    }

    for (const sym of seen) this.stepSignal(this.symbols.get(sym), now);

    if (!this.activeSymbol || !seen.has(this.activeSymbol)) {
      this.activeSymbol = seen.size ? [...seen][0] : this.activeSymbol;
    }

    if (!this.introduced && seen.size) {
      this.introduced = true;
      this.pushAlert('info', 'FEED', `connected · ${seen.size} symbols`, { velocity: 0 });
    }
  }

  // ---------------------------------------------------------- signal logic
  stepSignal(s, now) {
    if (!s || s.samples.length < WARMUP_SAMPLES) return;
    const v = s.velocity;
    const chop = this.chopLimit;

    // A pending break that never confirmed is discarded.
    if (s.pending && now - s.pending.at > BREAK_WINDOW_MS) s.pending = null;

    if (s.trend === 'flat') {
      if (s.pending) {
        if (s.pending.dir === 'bull') {
          if (v >= s.pending.vel * RUSH_MULTIPLIER) {
            s.trend = 'bull';
            s.pending = null;
            this.fire('buy', s);
          } else if (v < chop) {
            s.pending = null;
          }
        } else if (v <= s.pending.vel * RUSH_MULTIPLIER) {
          s.trend = 'bear';
          s.pending = null;
          this.fire('sell', s);
        } else if (v > -chop) {
          s.pending = null;
        }
        return;
      }

      // Arm only on a fresh crossing of the band.
      const wasInside = Math.abs(s.prevVelocity) <= chop;
      if (!wasInside) return;

      if (v >= chop) {
        s.pending = { dir: 'bull', at: now, vel: v };
        this.pushAlert('break', s.sym, `BULL BREAK · ${v.toFixed(2)} bps`, {
          price: s.price,
          velocity: v,
          dir: 'bull',
        });
      } else if (v <= -chop) {
        s.pending = { dir: 'bear', at: now, vel: v };
        this.pushAlert('break', s.sym, `BEAR BREAK · ${v.toFixed(2)} bps`, {
          price: s.price,
          velocity: v,
          dir: 'bear',
        });
      }
      return;
    }

    // In a trend — end it once velocity settles back inside the chop band.
    if (Math.abs(v) < chop * EXIT_RATIO) {
      const wasBull = s.trend === 'bull';
      s.trend = 'flat';
      s.pending = null;

      const closed = this.closePosition(s.sym, s.price);
      const suffix = closed ? ` · ${wasBull ? 'long' : 'short'} ${signedMoney(closed.gross)}` : '';
      this.pushAlert('end', s.sym, `TREND END${suffix}`, {
        price: s.price,
        velocity: v,
        dir: wasBull ? 'bull' : 'bear',
      });
    }
  }

  fire(side, s) {
    const bull = side === 'buy';
    this.pushAlert(bull ? 'buy' : 'sell', s.sym, bull ? 'BULL RUSH · buy confirmed' : 'BEAR DUMP · sell confirmed', {
      price: s.price,
      velocity: s.velocity,
      dir: bull ? 'bull' : 'bear',
    });
    this.openPosition(bull ? 'long' : 'short', s);
  }

  // ------------------------------------------------------- paper trading
  openPosition(side, s) {
    const previous = this.paper.position;
    if (previous) {
      const closed = this.closePosition(previous.symbol, this.markPrice(previous.symbol));
      if (closed) {
        this.pushAlert('close', closed.pos.symbol, `rotated · ${previous.side} ${signedMoney(closed.gross)}`, {
          price: closed.exit,
          pnl: round(closed.gross, 2),
          dir: previous.side === 'long' ? 'bull' : 'bear',
        });
      }
    }

    this.paper.position = {
      symbol: s.sym,
      side,
      entryPrice: s.price,
      qty: NOTIONAL / s.price,
      entryAt: Date.now(),
    };
  }

  markPrice(symbol) {
    return this.symbols.get(symbol)?.price ?? 0;
  }

  /** Closes the open position (optionally only for one symbol). Returns the fill. */
  closePosition(symbol, price) {
    const pos = this.paper.position;
    if (!pos || (symbol && pos.symbol !== symbol)) return null;

    const exit = Number.isFinite(price) && price > 0 ? price : pos.entryPrice;
    const gross = (exit - pos.entryPrice) * pos.qty * (pos.side === 'long' ? 1 : -1);

    this.paper.closedPnl += gross;
    this.paper.trades += 1;
    if (gross >= 0) this.paper.wins += 1;
    else this.paper.losses += 1;
    this.paper.position = null;

    return { pos, exit, gross };
  }

  // -------------------------------------------------------------- snapshot
  snapshot() {
    const now = Date.now();

    const quotes = [...this.symbols.values()].map((s) => ({
      sym: s.sym,
      price: s.price,
      changePct: s.changePct,
      velocity: round(s.velocity),
      trend: s.trend,
      pending: s.pending ? s.pending.dir : null,
      updatedAt: s.updatedAt,
      spark: s.samples.slice(-48).map((p) => round(p.v)),
    }));

    const active =
      this.activeSymbol && this.symbols.has(this.activeSymbol) ? this.activeSymbol : (quotes[0]?.sym ?? null);
    const series = (this.symbols.get(active)?.samples ?? [])
      .slice(-SERIES_POINTS)
      .map((p) => ({ t: p.t, v: round(p.v), p: p.p }));

    const pos = this.paper.position;
    const mark = pos ? this.markPrice(pos.symbol) : 0;
    const openPnl = pos ? (mark - pos.entryPrice) * pos.qty * (pos.side === 'long' ? 1 : -1) : 0;

    const age = this.feed.lastOkAt ? now - this.feed.lastOkAt : null;
    const status = !this.feed.lastOkAt
      ? this.feed.lastError
        ? 'error'
        : 'booting'
      : age > this.pollMs * 3
        ? 'stale'
        : 'live';

    return {
      serverTime: now,
      sampleInterval: this.pollMs,
      feed: {
        status,
        lastOkAt: this.feed.lastOkAt,
        lastError: this.feed.lastError,
        polls: this.feed.polls,
      },
      settings: { chopLimit: this.chopLimit, muted: this.muted, activeSymbol: active },
      quotes,
      series,
      paper: {
        position: pos ? { ...pos, mark, openPnl: round(openPnl, 2) } : null,
        closedPnl: round(this.paper.closedPnl, 2),
        openPnl: round(openPnl, 2),
        trades: this.paper.trades,
        wins: this.paper.wins,
        losses: this.paper.losses,
        equity: round(NOTIONAL + this.paper.closedPnl + openPnl, 2),
        notional: NOTIONAL,
      },
      alerts: this.alerts.slice(0, 40),
    };
  }

  // -------------------------------------------------------------- settings
  updateSettings(patch = {}) {
    if (patch.chopLimit !== undefined) {
      const next = Number(patch.chopLimit);
      if (Number.isFinite(next)) this.chopLimit = clamp(next, 0.1, 20);
    }
    if (typeof patch.muted === 'boolean') this.muted = patch.muted;
    if (typeof patch.activeSymbol === 'string' && this.symbols.has(patch.activeSymbol)) {
      this.activeSymbol = patch.activeSymbol;
    }
    return { chopLimit: this.chopLimit, muted: this.muted, activeSymbol: this.activeSymbol };
  }

  noteFetch(ok, error) {
    const wasError = Boolean(this.feed.lastError);
    if (ok) {
      this.feed.lastOkAt = Date.now();
      this.feed.polls += 1;
      if (wasError) {
        this.feed.lastError = null;
        this.pushAlert('info', 'FEED', 'reconnected');
      }
      return;
    }
    this.feed.lastError = error;
    if (!wasError) this.pushAlert('warn', 'FEED', `error · ${error}`);
  }
}
