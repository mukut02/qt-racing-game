// Player physics shared with the desktop game (plan E9). A pure ES module: no DOM, no globals, no traffic.
// It ports GameEngine::applySteering, updateDrift, applyCurveForce, the edge assist, computeAcceleration and
// integrateMotion from src/engine/GameEngine.cpp, in the same order, with the constants of src/engine/Tuning.h.
// tests/golden/physics_trace.csv (written by the C++ test) is replayed against it by `node --test tests/js`.
// Anything the desktop engine does that is not here (traffic, ADAS, slipstream, damage, scoring) stays in the caller.

export const TUNING = Object.freeze({
  kWorldUnitsPerMps: 62.0,
  kLowSpeedFlowBoost: 240.0,
  kLowSpeedBlendKmh: 22.0,
  kSimDt: 1 / 120,
  kDriftMinSlipRad: 0.12,
});

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

export function createState() {
  return { worldZ: 0, x: 0, speed: 0, steerAngle: 0, steerKey: 0, slipAngle: 0, isHandbraking: false, isOffroad: false };
}

// Track as the physics sees it: segment length and per-segment curve and elevation.
export function makeTrack(segLen, segments, { wrap = true } = {}) {
  const n = segments.length;
  return {
    segLen,
    length: n * segLen,
    wrap,
    find(worldZ) {
      let idx = Math.trunc(worldZ / segLen) % n;   // same truncation as Track::findSegment
      if (idx < 0) idx += n;
      return segments[idx];
    },
  };
}

// params: { accelRate, maxSpeed, gripMultiplier, lowSpeedTorqueBonus, highSpeedBoostBonus, brakeRate }
// input:  { throttle, brake, left, right, handbrake } (booleans)
export function step(s, input, track, params, dt = TUNING.kSimDt) {
  // --- applySteering
  // Keys ramp: about 0.17 s to full lock when held, twice as fast when reversing, 0.1 s back to centre (as GameEngine::applySteering).
  const keyDir = (input.right ? 1.0 : 0.0) - (input.left ? 1.0 : 0.0);
  const keyRate = keyDir !== 0.0 ? (s.steerKey * keyDir < 0.0 ? 12.0 : 6.0) : 10.0;
  const keyStep = keyRate * dt;
  s.steerKey = Math.abs(keyDir - s.steerKey) <= keyStep ? keyDir : s.steerKey + (keyDir > s.steerKey ? keyStep : -keyStep);
  const steerTarget = clamp(s.steerKey + 0.0, -1.0, 1.0);
  const steerSpeedFactor = clamp(1.0 - s.speed / 480.0, 0.60, 1.0);
  const steerInterp = steerTarget === 0 ? 18.0 : 15.0 * steerSpeedFactor;
  s.steerAngle += (steerTarget - s.steerAngle) * steerInterp * dt;
  const veff = Math.max(45.0, s.speed);
  const lateralGain = 3.0 * veff / (veff + 50.0);
  s.x += s.steerAngle * params.gripMultiplier * lateralGain * dt;

  // --- updateDrift (uses last tick's handbrake flag, as the desktop engine does)
  const hand = s.isHandbraking && s.speed > 40.0;
  const speedNorm = s.speed / 150.0;
  const forcing = s.steerAngle * speedNorm * (hand ? 3.0 : 0.12);
  let damping = hand ? 0.8 : 2.2;
  if (s.steerAngle * s.slipAngle < 0) damping *= 2.5;
  s.slipAngle += forcing * dt;
  s.slipAngle *= Math.exp(-damping * dt);
  s.slipAngle = clamp(s.slipAngle, -0.9, 0.9);
  if (s.speed < 10.0) s.slipAngle *= 0.9;
  s.x += s.slipAngle * (s.speed / 125.0) * 1.6 * dt;
  s.speed = Math.max(0.0, s.speed - Math.abs(s.slipAngle) * s.speed * 0.30 * dt);

  // --- applyCurveForce (ADAS off) and the soft road-edge assist
  const cur = track.find(s.worldZ);
  const next = track.find(s.worldZ + track.segLen);
  s.x -= cur.curve * (s.speed / 300.0) * 0.48 * dt;
  if (Math.abs(s.x) > 0.98) s.x += (s.x > 0 ? -1.0 : 1.0) * 0.6 * dt;
  s.isOffroad = Math.abs(s.x) > 1.02;

  // --- computeAcceleration
  const slope = (next.elevation - cur.elevation) / track.segLen;
  s.isHandbraking = !!input.handbrake;
  let accel = 0;
  if (input.throttle) {
    const topRef = Math.max(215.0, params.maxSpeed + 18.0);
    const powerFactor = clamp(1.0 - s.speed / topRef, 0.38, 1.0);
    const band = s.speed < 95.0 ? params.lowSpeedTorqueBonus
      : (s.speed > 130.0 ? params.highSpeedBoostBonus : params.lowSpeedTorqueBonus * 0.35);
    accel = (params.accelRate + band) * powerFactor;
  }
  accel += -slope * 35.0;
  if (input.brake) accel -= s.speed > 5 ? params.brakeRate : 25.0;
  if (input.handbrake) accel -= params.brakeRate * 1.6;
  accel -= 0.00018 * s.speed * s.speed + 4.0;
  if (s.isOffroad) {
    accel -= 65.0;
    if (s.speed > 110) s.speed -= 85.0 * dt;
  }

  // --- integrateMotion
  s.speed += accel * dt;
  if (input.brake && s.speed < 0) s.speed = Math.max(-45.0, s.speed);
  else s.speed = clamp(s.speed, 0.0, clamp(params.maxSpeed, 180.0, 250.0));
  const abs = Math.abs(s.speed);
  const sign = s.speed >= 0 ? 1.0 : -1.0;
  const worldSpeed = abs > 0.2
    ? sign * ((abs / 3.6) * TUNING.kWorldUnitsPerMps + TUNING.kLowSpeedFlowBoost * Math.min(1.0, abs / TUNING.kLowSpeedBlendKmh)) * dt
    : 0.0;
  s.worldZ += worldSpeed;
  if (track.wrap) {
    if (s.worldZ >= track.length) s.worldZ -= track.length;
    else if (s.worldZ < 0) { s.worldZ = 0; if (s.speed < 0) s.speed = 0; } // cannot reverse behind the start line
  }
  return worldSpeed;
}
