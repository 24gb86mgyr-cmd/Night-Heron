export type Trend = 'flat' | 'bull' | 'bear';
export type AlertKind = 'break' | 'buy' | 'sell' | 'end' | 'close' | 'info' | 'warn';

export interface Quote {
  sym: string;
  price: number;
  changePct: number;
  velocity: number;
  trend: Trend;
  pending: 'bull' | 'bear' | null;
  updatedAt: number;
  spark: number[];
}

export interface Sample {
  t: number;
  v: number;
  p: number;
}

export interface Alert {
  id: number;
  at: number;
  kind: AlertKind;
  symbol: string;
  message: string;
  price?: number;
  velocity?: number;
  pnl?: number;
  dir?: 'bull' | 'bear';
}

export interface Position {
  symbol: string;
  side: 'long' | 'short';
  entryPrice: number;
  qty: number;
  entryAt: number;
  mark: number;
  openPnl: number;
}

export interface Paper {
  position: Position | null;
  closedPnl: number;
  openPnl: number;
  trades: number;
  wins: number;
  losses: number;
  equity: number;
  notional: number;
}

export interface EngineState {
  serverTime: number;
  sampleInterval: number;
  feed: {
    status: 'live' | 'stale' | 'error' | 'booting';
    lastOkAt: number | null;
    lastError: string | null;
    polls: number;
  };
  settings: {
    chopLimit: number;
    muted: boolean;
    activeSymbol: string | null;
  };
  quotes: Quote[];
  series: Sample[];
  paper: Paper;
  alerts: Alert[];
}
