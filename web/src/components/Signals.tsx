import { money, signed } from '../lib/time';

interface Props {
  values: number[];
  up: boolean;
}

export function Sparkline({ values, up }: Props) {
  const w = 140;
  const h = 30;

  if (values.length < 2) {
    return <svg className="spark" viewBox={`0 0 ${w} ${h}`} preserveAspectRatio="none" aria-hidden="true" />;
  }

  const max = Math.max(...values.map(Math.abs), 0.4);
  const x = (i: number) => (i / (values.length - 1)) * w;
  const y = (v: number) => h / 2 - (v / max) * (h / 2 - 2);
  const line = values.map((v, i) => `${i ? 'L' : 'M'}${x(i).toFixed(1)},${y(v).toFixed(1)}`).join(' ');

  return (
    <svg className="spark" viewBox={`0 0 ${w} ${h}`} preserveAspectRatio="none" aria-hidden="true">
      <path d={`${line} L${w},${h / 2} L0,${h / 2} Z`} className={`spark-fill ${up ? 'up' : 'down'}`} />
      <path d={line} className={`spark-line ${up ? 'up' : 'down'}`} />
    </svg>
  );
}

export function VelocityPill({ velocity, muted }: { velocity: number; muted?: boolean }) {
  const tone = velocity > 0 ? 'up' : velocity < 0 ? 'down' : 'flat';
  return (
    <span className={`vel ${tone} ${muted ? 'is-muted' : ''}`}>
      {signed(velocity)} <em>bps</em>
    </span>
  );
}

export function Pnl({ value, className = '' }: { value: number; className?: string }) {
  const tone = value > 0 ? 'up' : value < 0 ? 'down' : 'flat';
  return (
    <span className={`num ${tone} ${className}`}>
      {value < 0 ? '−' : value > 0 ? '+' : ''}${money(Math.abs(value))}
    </span>
  );
}
