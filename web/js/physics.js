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
  // Steering (src/engine/Tuning.h): the nose turns first, then the car goes where it points
  kSteerSlowKmh: 60.0,
  kSteerFastKmh: 220.0,
  kYawSlowRad: 0.17,
  kYawFastRad: 0.10,
  kYawTurnInSlowPerS: 16.0,
  kYawTurnInFastPerS: 12.0,
  kYawStraightenSlowPerS: 32.0,
  kYawStraightenFastPerS: 40.0,
  kCalmFromKmh: 120.0,
  kCalmToKmh: 250.0,
  kCalmAmount: 0.18,
  kLateralRise: 1.35,
  kLateralMax: 1.05,
  kCurvePush: 0.26,
  kRollingKmh: 45.0,
  kGripSlipDamping: 4.5,
  // Airborne hills (src/engine/Tuning.h)
  kAirGravity: 6000.0,
  kAirMinKmh: 110.0,
  kAirMaxHeight: 450.0,
  kAirMaxRiseSpeed: 1100.0,
});

// Nitro (the Alt boost): mirrors GameEngine::nitroAcceleration and the cap handling in integrateMotion, with the numbers of
// data/feel.json "nitro" (tests/js checks they agree). Damage, wet tyres and fuel are not in this port, so those factors are 1.
export const NITRO = Object.freeze({
  startBar: 0.3, fillSeconds: 45, drainSeconds: 4.0, relockBar: 0.15, accelKmhPerS: 55, topSpeedBonus: 0.10,
  steerPenalty: 0.35, slipPenalty: 1.2, bleedKmhPerS: 14,
});

const clamp = (v, lo, hi) => Math.max(lo, Math.min(hi, v));

// A value that goes from `slow` to `fast` with speed (mirrors tuning::steerBySpeed).
function steerBySpeed(kmh, slow, fast) {
  return slow + (fast - slow) * clamp((kmh - TUNING.kSteerSlowKmh) / (TUNING.kSteerFastKmh - TUNING.kSteerSlowKmh), 0.0, 1.0);
}

export function createState() {
  return { worldZ: 0, x: 0, speed: 0, steerAngle: 0, heading: 0, steerKey: 0, slipAngle: 0, isHandbraking: false, isOffroad: false,
    airborne: false, airHeight: 0, airVy: 0, airTime: 0, prevRoadVy: 0, roadVyKnown: false,
    nitroBar: NITRO.startBar, nitroActive: false, nitroLocked: false, nitroOverCap: false };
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
    at(index) { // like Track::getSegment: any index, wrapped
      return segments[((index % n) + n) % n];
    },
  };
}

// params: { accelRate, maxSpeed, gripMultiplier, lowSpeedTorqueBonus, highSpeedBoostBonus, brakeRate }
// input:  { throttle, brake, left, right, handbrake } (booleans)
export function step(s, input, track, params, dt = TUNING.kSimDt) {
  // --- applySteering
  // Keys ramp: 3.5/s while |steerKey| < 0.35, then 7/s; reversing 12/s, releasing 24/s (as GameEngine::applySteering).
  const keyDir = (input.right ? 1.0 : 0.0) - (input.left ? 1.0 : 0.0);
  const keyRate = keyDir !== 0.0 ? (s.steerKey * keyDir < 0.0 ? 12.0 : (Math.abs(s.steerKey) < 0.35 ? 3.5 : 7.0)) : 24.0;
  const keyStep = keyRate * dt;
  s.steerKey = Math.abs(keyDir - s.steerKey) <= keyStep ? keyDir : s.steerKey + (keyDir > s.steerKey ? keyStep : -keyStep);
  const steerTarget = clamp(s.steerKey + 0.0, -1.0, 1.0);
  const steerSpeedFactor = clamp(1.0 - s.speed / 480.0, 0.60, 1.0);
  const steerInterp = steerTarget === 0 ? 22.0 : 20.0 * steerSpeedFactor;
  s.steerAngle += (steerTarget - s.steerAngle) * steerInterp * dt;
  const shaped = steerTarget * (0.40 + 0.60 * Math.abs(steerTarget)); // the heading follows the input, one delay only
  const kmh = Math.abs(s.speed); // speed-sensitive, as GameEngine::applySteering
  const yawMax = steerBySpeed(kmh, TUNING.kYawSlowRad, TUNING.kYawFastRad);
  const yawTarget = shaped * yawMax;
  const straightening = Math.abs(yawTarget) < Math.abs(s.heading) || yawTarget * s.heading < 0.0;
  const yawRate = straightening ? steerBySpeed(kmh, TUNING.kYawStraightenSlowPerS, TUNING.kYawStraightenFastPerS)
    : steerBySpeed(kmh, TUNING.kYawTurnInSlowPerS, TUNING.kYawTurnInFastPerS);
  s.heading += (yawTarget - s.heading) * Math.min(1.0, yawRate * dt);
  const veff = Math.max(TUNING.kRollingKmh, Math.abs(s.speed));
  const rolling = Math.min(1.0, Math.abs(s.speed) / TUNING.kRollingKmh);
  const calm = 1.0 - TUNING.kCalmAmount * clamp((kmh - TUNING.kCalmFromKmh) / (TUNING.kCalmToKmh - TUNING.kCalmFromKmh), 0.0, 1.0);
  const lateralGain = Math.min(TUNING.kLateralRise * veff / (veff + 40.0), TUNING.kLateralMax) * rolling * calm;
  let lateral = s.heading / yawMax * params.gripMultiplier * lateralGain * dt;
  if (s.airborne) lateral *= 0.35; // almost no steering with the wheels in the air
  s.x += lateral;

  // --- updateDrift (uses last tick's handbrake flag, as the desktop engine does); frozen while airborne
  if (!s.airborne) {
  const hand = s.isHandbraking && s.speed > 40.0;
  const speedNorm = s.speed / 150.0;
  const forcing = hand ? s.steerAngle * speedNorm * 3.0 : 0.0;
  let damping = hand ? 0.8 : TUNING.kGripSlipDamping;
  if (s.steerAngle * s.slipAngle < 0) damping *= 2.5;
  s.slipAngle += forcing * dt;
  s.slipAngle *= Math.exp(-damping * dt);
  s.slipAngle = clamp(s.slipAngle, -0.9, 0.9);
  if (s.speed < 10.0) s.slipAngle *= 0.9;
  s.x += s.slipAngle * (s.speed / 125.0) * 1.6 * dt;
  s.speed = Math.max(0.0, s.speed - Math.abs(s.slipAngle) * s.speed * 0.30 * dt);
  }

  // --- applyCurveForce (ADAS off) and the soft road-edge assist
  const cur = track.find(s.worldZ);
  const next = track.find(s.worldZ + track.segLen);
  s.x -= cur.curve * (s.speed / 300.0) * TUNING.kCurvePush * dt;
  if (!s.airborne && Math.abs(s.x) > 0.98) s.x += (s.x > 0 ? -1.0 : 1.0) * 0.6 * dt;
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
    accel += nitroAcceleration(s, input, params, dt); // 0 unless the boost is burning
  } else {
    nitroIdle(s, dt);
  }
  accel += -slope * 35.0;
  if (input.brake) accel -= s.speed > 5 ? params.brakeRate : 25.0;
  if (input.handbrake) accel -= params.brakeRate * 1.6;
  const dragAndRolling = 0.00018 * s.speed * s.speed + 4.0;
  if (s.airborne) {
    accel = -dragAndRolling; // no engine, brakes or slope force with the wheels off the ground
  } else {
    accel -= dragAndRolling;
    if (s.isOffroad) {
      accel -= 65.0;
      if (s.speed > 110) s.speed -= 85.0 * dt;
    }
  }

  // --- integrateMotion
  const speedBefore = s.speed;
  s.speed += accel * dt;
  if (input.brake && s.speed < 0) s.speed = Math.max(-45.0, s.speed);
  else {
    const baseCap = clamp(params.maxSpeed, 180.0, 250.0);
    let cap = baseCap;
    if (s.nitroActive) {
      s.nitroOverCap = true;
      cap = baseCap * (1.0 + NITRO.topSpeedBonus);
    } else if (s.nitroOverCap) { // it stopped: the extra speed falls away instead of being cut off
      // from the speed before this tick's drive: measured after it, the cap would climb with the engine
      if (s.speed > baseCap) cap = Math.max(baseCap, speedBefore - NITRO.bleedKmhPerS * dt);
      else s.nitroOverCap = false;
    }
    s.speed = clamp(s.speed, 0.0, cap);
  }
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
  updateAirborne(s, track, worldSpeed, dt);
  return worldSpeed;
}

// Mirrors GameEngine::smoothRoadSlope and updateAirborne (the vertical state; events, damage and shake stay in the engine).
function nitroAcceleration(s, input, params, dt) {
  if (s.nitroLocked && s.nitroBar >= NITRO.relockBar) s.nitroLocked = false;
  const want = !!input.nitro && !s.airborne && !s.isOffroad && !s.nitroLocked && s.nitroBar > 0.0;
  if (!want) {
    s.nitroActive = false;
    s.nitroBar = Math.min(1.0, s.nitroBar + dt / NITRO.fillSeconds);
    return 0.0;
  }
  s.nitroActive = true;
  s.nitroBar -= dt / NITRO.drainSeconds;
  if (s.nitroBar <= 0.0) { // dry: this tick still burns, then it locks
    s.nitroBar = 0.0;
    s.nitroLocked = true;
    s.nitroActive = false;
  }
  const nitroCap = clamp(params.maxSpeed, 180.0, 250.0) * (1.0 + NITRO.topSpeedBonus);
  const taper = clamp((nitroCap - s.speed) / (0.5 * nitroCap), 0.0, 1.0);
  const traction = clamp(1.0 - NITRO.steerPenalty * Math.abs(s.steerAngle) - NITRO.slipPenalty * Math.abs(s.slipAngle), 0.25, 1.0);
  return NITRO.accelKmhPerS * taper * traction;
}

function nitroIdle(s, dt) {
  s.nitroActive = false;
  if (s.nitroLocked && s.nitroBar >= NITRO.relockBar) s.nitroLocked = false;
  s.nitroBar = Math.min(1.0, s.nitroBar + dt / NITRO.fillSeconds);
}

function smoothRoadSlope(track, z) {
  const t = z / track.segLen - 0.5;
  const i = Math.floor(t);
  const f = t - i;
  const slopeAt = (k) => (track.at(k + 1).elevation - track.at(k).elevation) / track.segLen;
  return slopeAt(i) * (1.0 - f) + slopeAt(i + 1) * f;
}

function updateAirborne(s, track, worldSpeed, dt) {
  if (dt <= 0.0) return;
  const roadVy = smoothRoadSlope(track, s.worldZ) * worldSpeed / dt;
  const roadAcc = s.roadVyKnown ? (roadVy - s.prevRoadVy) / dt : 0.0;
  s.prevRoadVy = roadVy;
  s.roadVyKnown = true;
  if (!s.airborne) {
    if (s.speed >= TUNING.kAirMinKmh && roadAcc < -TUNING.kAirGravity) {
      s.airborne = true;
      s.airHeight = 0.0;
      s.airVy = 0.0;
      s.airTime = 0.0;
    }
    return;
  }
  s.airTime += dt;
  const g = TUNING.kAirGravity * (s.airTime > 1.0 ? 3.0 : 1.0);
  s.airVy += (-g - roadAcc) * dt;
  s.airVy = Math.min(s.airVy, TUNING.kAirMaxRiseSpeed);
  s.airHeight += s.airVy * dt;
  if (s.airHeight > TUNING.kAirMaxHeight) {
    s.airHeight = TUNING.kAirMaxHeight;
    s.airVy = Math.min(s.airVy, 0.0);
  }
  if (s.airHeight > 0.0) return;
  const landVy = s.airVy;
  s.airborne = false;
  s.airHeight = 0.0;
  s.airVy = 0.0;
  const sev = clamp((Math.abs(landVy) - 1200.0) / 2400.0, 0.0, 1.0);
  s.speed *= 1.0 - 0.03 * sev;
}
