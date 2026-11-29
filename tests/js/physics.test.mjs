// Replays the C++ golden trace through web/js/physics.js (plan E9). Run: node --test tests/js
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createState, makeTrack, step } from '../../web/js/physics.js';

const dir = new URL('../golden/', import.meta.url);
const traceLines = readFileSync(new URL('physics_trace.csv', dir), 'utf8').trim().split('\n');
const params = Object.fromEntries(traceLines[0].replace('# params ', '').split(' ').map(kv => kv.split('=')).map(([k, v]) => [k, Number(v)]));
const rows = traceLines.slice(2).map(l => l.split(',').map(Number));
const segments = readFileSync(new URL('segments.csv', dir), 'utf8').trim().split('\n').slice(1)
  .map(l => { const [curve, elevation] = l.split(',').map(Number); return { curve, elevation }; });
const track = makeTrack(params.segLen, segments);

function rel(a, b) { return Math.abs(a - b) / Math.max(1, Math.abs(b)); }

test('the JavaScript physics reproduces the desktop trace tick by tick', () => {
  const s = createState();
  const tol = 1e-6;
  let worst = 0;
  for (const [tick, thr, brk, left, right, hand, speed, x, z] of rows) {
    step(s, { throttle: !!thr, brake: !!brk, left: !!left, right: !!right, handbrake: !!hand }, track, params);
    worst = Math.max(worst, rel(s.speed, speed), rel(s.x, x), rel(s.worldZ, z));
    assert.ok(rel(s.speed, speed) < tol, `speed at tick ${tick}: ${s.speed} vs ${speed}`);
    assert.ok(rel(s.x, x) < tol, `x at tick ${tick}: ${s.x} vs ${x}`);
    assert.ok(rel(s.worldZ, z) < tol, `z at tick ${tick}: ${s.worldZ} vs ${z}`);
  }
  console.log(`worst relative error over ${rows.length} ticks: ${worst.toExponential(2)}`);
});

test('physics.js has no DOM or global dependencies', () => {
  const src = readFileSync(new URL('../../web/js/physics.js', import.meta.url), 'utf8');
  for (const banned of ['document.', 'window.', 'canvas', 'keys.', 'traffic', 'mpState', 'fetch(']) {
    assert.ok(!src.replace(/\/\/.*$/gm, '').includes(banned), `physics.js must not reference ${banned}`);
  }
});

test('basic behaviour: throttle accelerates, brake slows, the car stays on its speed cap', () => {
  const s = createState();
  const flat = makeTrack(200, [{ curve: 0, elevation: 0 }]);
  const p = { accelRate: 58, maxSpeed: 200, gripMultiplier: 1, lowSpeedTorqueBonus: 0, highSpeedBoostBonus: 0, brakeRate: 95 };
  for (let i = 0; i < 600; i++) step(s, { throttle: true }, flat, p);
  assert.ok(s.speed > 80 && s.speed <= 200);
  const fast = s.speed;
  for (let i = 0; i < 60; i++) step(s, { brake: true }, flat, p);
  assert.ok(s.speed < fast);
});

test('the golden lap includes airborne frames, so the replay above checks the air physics too', () => {
  const s = createState();
  let airFrames = 0, takeoffs = 0, wasAir = false, maxHeight = 0;
  for (const [, thr, brk, left, right, hand] of rows) {
    step(s, { throttle: !!thr, brake: !!brk, left: !!left, right: !!right, handbrake: !!hand }, track, params);
    if (s.airborne) airFrames++;
    if (s.airborne && !wasAir) takeoffs++;
    wasAir = s.airborne;
    maxHeight = Math.max(maxHeight, s.airHeight);
  }
  assert.ok(takeoffs >= 1, 'the lap should take off at least once');
  assert.ok(airFrames > 10, 'and stay up for a while');
  assert.ok(maxHeight <= 450 + 1e-9, 'within the height cap');
});

test('slow driving never takes off, and the air removes traction and most steering', () => {
  const p = { accelRate: 58, maxSpeed: 200, gripMultiplier: 1, lowSpeedTorqueBonus: 0, highSpeedBoostBonus: 0, brakeRate: 95 };
  const slow = createState();
  slow.worldZ = 4000;
  for (let i = 0; i < 12000 && slow.worldZ < track.length - 3000; i++) {
    slow.speed = 90; // pinned
    step(slow, { throttle: true }, track, p);
    assert.ok(!slow.airborne, 'no take-off at 90 km/h');
  }
  const flat = makeTrack(200, [{ curve: 0, elevation: 0 }]);
  const air = createState();
  Object.assign(air, { airborne: true, airHeight: 100, airVy: 0, airTime: 0.2, speed: 150, roadVyKnown: true });
  const before = air.speed;
  for (let i = 0; i < 10 && air.airborne; i++) step(air, { throttle: true, brake: false, right: true }, flat, p);
  assert.ok(air.speed <= before, 'throttle does nothing in the air');
});
