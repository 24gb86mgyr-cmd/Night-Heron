import type { AlertKind } from './types';

// Squawk Box is a noisy machine on purpose — but browsers block audio until a
// gesture, so playback only starts once the operator unmutes.

let ctx: AudioContext | null = null;

function context() {
  if (!ctx) {
    const Ctor = window.AudioContext ?? (window as unknown as { webkitAudioContext?: typeof AudioContext }).webkitAudioContext;
    if (!Ctor) return null;
    ctx = new Ctor();
  }
  if (ctx.state === 'suspended') void ctx.resume();
  return ctx;
}

const TONES: Partial<Record<AlertKind, Array<[number, number, number]>>> = {
  buy: [
    [520, 0, 0.12],
    [780, 0.1, 0.16],
  ],
  sell: [
    [420, 0, 0.12],
    [260, 0.1, 0.2],
  ],
  break: [[640, 0, 0.09]],
  end: [[360, 0, 0.1]],
  close: [[480, 0, 0.1]],
};

export function playAlert(kind: AlertKind) {
  const tones = TONES[kind];
  if (!tones) return;
  const audio = context();
  if (!audio) return;

  for (const [freq, delay, duration] of tones) {
    const osc = audio.createOscillator();
    const gain = audio.createGain();
    const at = audio.currentTime + delay;

    osc.type = kind === 'buy' || kind === 'sell' ? 'square' : 'triangle';
    osc.frequency.setValueAtTime(freq, at);
    gain.gain.setValueAtTime(0.0001, at);
    gain.gain.exponentialRampToValueAtTime(0.16, at + 0.012);
    gain.gain.exponentialRampToValueAtTime(0.0001, at + duration);

    osc.connect(gain).connect(audio.destination);
    osc.start(at);
    osc.stop(at + duration + 0.02);
  }
}
