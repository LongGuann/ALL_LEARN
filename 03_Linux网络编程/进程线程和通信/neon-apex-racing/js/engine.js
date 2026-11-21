/**
 * @fileoverview Core arcade racing simulation engine with fixed-timestep physics,
 * centrifugal curves, drifting with nitro charging, AI rivals, and lap/record tracking.
 */

import {
  buildTrack,
  DIFFICULTY_PRESETS,
  SEGMENT_LENGTH,
} from './tracks.js';

const STORAGE_KEY = 'apex-drift-records-v1';
const BASE_MAX_SPEED = 14800; // Internal world units/sec (~310 km/h)
const NITRO_MAX_SPEED = 18600; // (~390 km/h)
const RIVAL_COLORS = [
  '#38bdf8',
  '#facc15',
  '#4ade80',
  '#f472b6',
  '#fb923c',
  '#c084fc',
  '#e2e8f0',
];

/**
 * Formats seconds into MM:SS.cc string.
 * @param {number} seconds
 * @return {string}
 */
export function formatTime(seconds) {
  if (!Number.isFinite(seconds) || seconds < 0) return '--:--.--';
  const mins = Math.floor(seconds / 60);
  const secs = Math.floor(seconds % 60);
  const centis = Math.floor((seconds * 100) % 100);
  return `${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}.${String(centis).padStart(2, '0')}`;
}

export class RaceEngine {
  /**
   * @param {object} callbacks Event hooks for audio/UI feedback.
   */
  constructor(callbacks) {
    this.callbacks = callbacks;

    this.settings = {
      trackId: 'neon-coast',
      difficulty: 'pro',
      carColor: 'crimson',
      totalLaps: 3,
    };

    /** @type {'menu'|'countdown'|'racing'|'paused'|'finished'} */
    this.phase = 'menu';
    this.track = buildTrack(this.settings.trackId);
    this.rivals = [];
    this.records = this.loadRecords();

    this.countdownTimer = 0;
    this.lastCountdownDigit = 4;

    this.resetRaceState();
  }

  loadRecords() {
    try {
      const raw = localStorage.getItem(STORAGE_KEY);
      return raw ? JSON.parse(raw) : {};
    } catch {
      return {};
    }
  }

  saveRecords() {
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(this.records));
    } catch {
      // Ignore storage quota errors in restricted browsing contexts.
    }
  }

  /**
   * Updates race settings and rebuilds the track if needed.
   * @param {Partial<typeof this.settings>} next
   */
  applySettings(next) {
    const trackChanged = next.trackId && next.trackId !== this.settings.trackId;
    Object.assign(this.settings, next);
    if (trackChanged) {
      this.track = buildTrack(this.settings.trackId);
    }
    this.resetRaceState();
  }

  resetRaceState() {
    for (const seg of this.track.segments) {
      seg.cars.length = 0;
    }

    this.player = {
      x: 0,
      position: 0,
      totalDistance: 0,
      speed: 0,
      speedRatio: 0,
      steer: 0,
      driftAngle: 0,
      drifting: false,
      braking: false,
      offRoad: false,
      nitro: 0.6,
      nitroActive: false,
      lap: 1,
      lapTime: 0,
      bestLapTime: Infinity,
      totalTime: 0,
      driftScore: 0,
      rank: 8,
    };

    this.skyOffset = 0;
    this.hillOffset = 0;
    this.spawnRivals();
  }

  spawnRivals() {
    const preset = DIFFICULTY_PRESETS[this.settings.difficulty] ?? DIFFICULTY_PRESETS.pro;
    const count = 7;
    this.rivals = [];

    for (let i = 0; i < count; i++) {
      const z = (i + 1) * 520 + (i % 2) * 180;
      const offset = (i % 2 === 0 ? -0.45 : 0.45) + ((i % 3) - 1) * 0.12;
      const speedFactor = preset.rivalSpeedFactor * (0.88 + (i / count) * 0.22);
      const rival = {
        id: i,
        offset,
        targetOffset: offset,
        z,
        totalDistance: z,
        baseSpeed: BASE_MAX_SPEED * speedFactor,
        speed: BASE_MAX_SPEED * speedFactor * 0.5,
        color: RIVAL_COLORS[i % RIVAL_COLORS.length],
        laneTimer: 1.5 + i * 0.4,
      };
      this.rivals.push(rival);
      const seg = this.findSegment(rival.z);
      seg.cars.push(rival);
    }
  }

  /**
   * Starts a new race with a 3-2-1-GO countdown.
   */
  startRace() {
    this.resetRaceState();
    this.phase = 'countdown';
    this.countdownTimer = 2.85;
    this.lastCountdownDigit = 4;
    this.callbacks.onBanner?.('3');
    this.callbacks.onCountdown?.(false);
    this.callbacks.onAnnounce?.(`比赛即将在${this.track.config.name}开始，倒计时 3 秒`);
  }

  pause() {
    if (this.phase === 'racing' || this.phase === 'countdown') {
      this.phaseBeforePause = this.phase;
      this.phase = 'paused';
      this.callbacks.onAnnounce?.('比赛已暂停');
      return true;
    }
    return false;
  }

  resume() {
    if (this.phase === 'paused') {
      this.phase = this.phaseBeforePause || 'racing';
      this.callbacks.onAnnounce?.('比赛已继续');
      return true;
    }
    return false;
  }

  returnToMenu() {
    this.phase = 'menu';
    this.resetRaceState();
    this.callbacks.onBanner?.('');
  }

  findSegment(z) {
    const len = this.track.segments.length;
    const idx = ((Math.floor(z / SEGMENT_LENGTH) % len) + len) % len;
    return this.track.segments[idx];
  }

  /**
   * Advances simulation by dt seconds.
   * @param {number} dt Delta time in seconds (clamped).
   * @param {{left: boolean, right: boolean, accelerate: boolean, brake: boolean, nitro: boolean}} input
   */
  update(dt, input) {
    // Gentle camera cruise preview in menu state
    if (this.phase === 'menu') {
      this.player.position = (this.player.position + dt * 3600) % this.track.trackLength;
      const seg = this.findSegment(this.player.position);
      this.skyOffset += seg.curve * dt * 0.08;
      this.hillOffset += seg.curve * dt * 0.16;
      return;
    }

    if (this.phase === 'paused' || this.phase === 'finished') {
      return;
    }

    if (this.phase === 'countdown') {
      this.countdownTimer -= dt;
      const digit = Math.ceil(this.countdownTimer);
      if (digit < this.lastCountdownDigit && digit >= 1) {
        this.lastCountdownDigit = digit;
        this.callbacks.onBanner?.(String(digit));
        this.callbacks.onCountdown?.(false);
      }
      if (this.countdownTimer <= 0) {
        this.phase = 'racing';
        this.callbacks.onBanner?.('GO!', 850);
        this.callbacks.onCountdown?.(true);
        this.callbacks.onAnnounce?.('发车！');
      }
      return;
    }

    const p = this.player;
    const seg = this.findSegment(p.position);

    // 1. Nitro activation & drain
    const wantsNitro = input.nitro && (p.nitroActive ? p.nitro > 0.01 : p.nitro >= 0.2);
    p.nitroActive = wantsNitro && p.speed > 2600;
    if (p.nitroActive) {
      p.nitro = Math.max(0, p.nitro - dt * 0.34);
    }

    // 2. Longitudinal acceleration & braking
    const maxSpeed = p.nitroActive ? NITRO_MAX_SPEED : BASE_MAX_SPEED;
    const accel = p.nitroActive ? 10500 : 6200;
    p.braking = input.brake && p.speed > 500;

    if (input.accelerate || p.nitroActive) {
      p.speed += accel * dt;
    } else if (input.brake) {
      p.speed -= 13200 * dt;
    } else {
      p.speed -= 2800 * dt;
    }

    // Off-road grass drag
    p.offRoad = Math.abs(p.x) > 1.02;
    if (p.offRoad && p.speed > BASE_MAX_SPEED * 0.45) {
      p.speed -= 7800 * dt;
    }

    p.speed = Math.max(0, Math.min(maxSpeed, p.speed));
    p.speedRatio = Math.min(1, p.speed / BASE_MAX_SPEED);

    // 3. Steering, centrifugal curve pull, and drift nitro recharge
    const steerInput = (input.right ? 1 : 0) - (input.left ? 1 : 0);
    p.steer += (steerInput - p.steer) * Math.min(1, dt * 11);

    const dx = dt * 1.95 * Math.min(1, p.speedRatio * 1.25);
    p.x += p.steer * dx;

    // Centrifugal force pushes car outward on curves
    const centrifugal = dx * p.speedRatio * seg.curve * 0.34;
    p.x -= centrifugal;
    p.x = Math.max(-1.85, Math.min(1.85, p.x));

    // Drifting when carving fast bends cleanly on tarmac
    const isDrifting =
      !p.offRoad &&
      p.speedRatio > 0.56 &&
      Math.abs(p.steer) > 0.45 &&
      Math.abs(seg.curve) > 1.1;
    p.drifting = isDrifting;

    const targetDrift = isDrifting ? p.steer : 0;
    p.driftAngle += (targetDrift - p.driftAngle) * Math.min(1, dt * 8);

    if (isDrifting) {
      p.nitro = Math.min(1, p.nitro + dt * 0.16);
      p.driftScore += Math.round(dt * 420 * p.speedRatio);
    }

    // 4. Advance road position & parallax offsets
    const prevPos = p.position;
    const distDelta = p.speed * dt;
    p.position = (p.position + distDelta) % this.track.trackLength;
    p.totalDistance += distDelta;
    p.totalTime += dt;
    p.lapTime += dt;

    this.skyOffset += seg.curve * p.speedRatio * dt * 0.42;
    this.hillOffset += seg.curve * p.speedRatio * dt * 0.85;

    // 5. Update AI rivals & check collisions
    this.updateRivals(dt);

    // 6. Compute race rank among all 8 cars
    let rank = 1;
    for (const rival of this.rivals) {
      if (rival.totalDistance > p.totalDistance) rank++;
    }
    p.rank = rank;

    // 7. Lap completion check
    if (p.position < prevPos && p.totalDistance > this.track.trackLength * 0.5) {
      if (p.lapTime < p.bestLapTime) {
        p.bestLapTime = p.lapTime;
      }

      if (p.lap >= this.settings.totalLaps) {
        this.finishRace();
      } else {
        p.lap += 1;
        p.lapTime = 0;
        p.nitro = Math.min(1, p.nitro + 0.25);
        this.callbacks.onLap?.(p.lap, this.settings.totalLaps);
        this.callbacks.onBanner?.(
          p.lap === this.settings.totalLaps ? 'FINAL LAP!' : `LAP ${p.lap} / ${this.settings.totalLaps}`,
          1300,
        );
        this.callbacks.onAnnounce?.(`进入第 ${p.lap} 圈，共 ${this.settings.totalLaps} 圈`);
      }
    }
  }

  updateRivals(dt) {
    const p = this.player;
    const preset = DIFFICULTY_PRESETS[this.settings.difficulty] ?? DIFFICULTY_PRESETS.pro;

    for (const rival of this.rivals) {
      const oldSeg = this.findSegment(rival.z);

      // Smooth rubber-banding keeps the pack competitive without feeling unfair
      const gap = p.totalDistance - rival.totalDistance;
      let targetSpeed = rival.baseSpeed;
      if (gap > 6000) {
        targetSpeed *= 1 + 0.14 * preset.rivalAggression;
      } else if (gap < -9000) {
        targetSpeed *= 0.9;
      }

      rival.speed += (targetSpeed - rival.speed) * Math.min(1, dt * 2.5);
      const step = rival.speed * dt;
      rival.z = (rival.z + step) % this.track.trackLength;
      rival.totalDistance += step;

      // Occasional lane changes
      rival.laneTimer -= dt;
      if (rival.laneTimer <= 0) {
        rival.laneTimer = 2.4 + Math.random() * 3.5;
        rival.targetOffset = (Math.random() - 0.5) * 1.35;
      }
      rival.offset += (rival.targetOffset - rival.offset) * Math.min(1, dt * 2.2);

      // Re-bucket into road segment for painter's algorithm rendering
      const newSeg = this.findSegment(rival.z);
      if (oldSeg !== newSeg) {
        const idx = oldSeg.cars.indexOf(rival);
        if (idx !== -1) oldSeg.cars.splice(idx, 1);
        newSeg.cars.push(rival);
      }

      // Check collision with player car (near player camera Z)
      const relZ = ((rival.z - p.position) % this.track.trackLength + this.track.trackLength) % this.track.trackLength;
      if (relZ > 220 && relZ < 520) {
        const lateralDist = Math.abs(rival.offset - p.x);
        if (lateralDist < 0.34) {
          // Bump player back & deflect slightly
          p.speed = Math.min(p.speed, rival.speed * 0.72);
          p.x += p.x >= rival.offset ? 0.18 : -0.18;
          this.callbacks.onCollision?.();
        }
      }
    }
  }

  finishRace() {
    this.phase = 'finished';
    const p = this.player;
    const trackId = this.settings.trackId;
    const prev = this.records[trackId];

    let isNewRecord = false;
    if (!prev || p.totalTime < prev.bestTime) {
      isNewRecord = true;
    }

    this.records[trackId] = {
      bestTime: prev ? Math.min(prev.bestTime, p.totalTime) : p.totalTime,
      bestRank: prev ? Math.min(prev.bestRank, p.rank) : p.rank,
      bestScore: prev ? Math.max(prev.bestScore, p.driftScore) : p.driftScore,
    };
    this.saveRecords();

    this.callbacks.onFinish?.({
      rank: p.rank,
      totalTime: p.totalTime,
      bestLapTime: p.bestLapTime,
      driftScore: p.driftScore,
      isNewRecord,
      trackName: this.track.config.name,
    });
  }

  getSnapshot() {
    return {
      phase: this.phase,
      track: this.track,
      player: this.player,
      rivals: this.rivals,
      skyOffset: this.skyOffset,
      hillOffset: this.hillOffset,
      carColor: this.settings.carColor,
      totalLaps: this.settings.totalLaps,
    };
  }
}
