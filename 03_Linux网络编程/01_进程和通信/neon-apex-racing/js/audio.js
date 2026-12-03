/**
 * @fileoverview Procedural Web Audio synthesizer for engine RPM, drift tires,
 * nitro boost, collisions, and race chimes. Never auto-plays before user gesture.
 */

export class RaceAudio {
  constructor() {
    /** @type {AudioContext|null} */
    this.ctx = null;
    /** @type {GainNode|null} */
    this.masterGain = null;
    /** @type {OscillatorNode|null} */
    this.engineOsc = null;
    /** @type {OscillatorNode|null} */
    this.subOsc = null;
    /** @type {GainNode|null} */
    this.engineGain = null;
    /** @type {GainNode|null} */
    this.driftGain = null;
    /** @type {GainNode|null} */
    this.nitroGain = null;

    this.muted = false;
    this.volume = 0.55;
    this.initialized = false;
  }

  /**
   * Lazily initializes Web Audio graph after a user interaction.
   */
  unlock() {
    if (this.initialized) {
      if (this.ctx && this.ctx.state === 'suspended') {
        this.ctx.resume().catch(() => {});
      }
      return;
    }

    const AudioCtx = window.AudioContext || window.webkitAudioContext;
    if (!AudioCtx) return;

    this.ctx = new AudioCtx();
    this.masterGain = this.ctx.createGain();
    this.masterGain.gain.value = this.muted ? 0 : this.volume;
    this.masterGain.connect(this.ctx.destination);

    // Engine sawtooth + sub-harmonic triangle through warm lowpass filter
    const engineFilter = this.ctx.createBiquadFilter();
    engineFilter.type = 'lowpass';
    engineFilter.frequency.value = 420;

    this.engineGain = this.ctx.createGain();
    this.engineGain.gain.value = 0;

    this.engineOsc = this.ctx.createOscillator();
    this.engineOsc.type = 'sawtooth';
    this.engineOsc.frequency.value = 65;

    this.subOsc = this.ctx.createOscillator();
    this.subOsc.type = 'triangle';
    this.subOsc.frequency.value = 32.5;

    this.engineOsc.connect(engineFilter);
    this.subOsc.connect(engineFilter);
    engineFilter.connect(this.engineGain);
    this.engineGain.connect(this.masterGain);

    this.engineOsc.start();
    this.subOsc.start();

    // Shared white noise buffer for tire drift screech & nitro jet
    const bufferSize = this.ctx.sampleRate * 1.5;
    const noiseBuffer = this.ctx.createBuffer(1, bufferSize, this.ctx.sampleRate);
    const data = noiseBuffer.getChannelData(0);
    for (let i = 0; i < bufferSize; i++) {
      data[i] = Math.random() * 2 - 1;
    }

    const driftNoise = this.ctx.createBufferSource();
    driftNoise.buffer = noiseBuffer;
    driftNoise.loop = true;
    const driftFilter = this.ctx.createBiquadFilter();
    driftFilter.type = 'bandpass';
    driftFilter.frequency.value = 1450;
    driftFilter.Q.value = 4.5;
    this.driftGain = this.ctx.createGain();
    this.driftGain.gain.value = 0;
    driftNoise.connect(driftFilter);
    driftFilter.connect(this.driftGain);
    this.driftGain.connect(this.masterGain);
    driftNoise.start();

    const nitroNoise = this.ctx.createBufferSource();
    nitroNoise.buffer = noiseBuffer;
    nitroNoise.loop = true;
    const nitroFilter = this.ctx.createBiquadFilter();
    nitroFilter.type = 'bandpass';
    nitroFilter.frequency.value = 620;
    nitroFilter.Q.value = 1.4;
    this.nitroGain = this.ctx.createGain();
    this.nitroGain.gain.value = 0;
    nitroNoise.connect(nitroFilter);
    nitroFilter.connect(this.nitroGain);
    this.nitroGain.connect(this.masterGain);
    nitroNoise.start();

    this.initialized = true;
  }

  /**
   * Sets mute state.
   * @param {boolean} muted
   */
  setMuted(muted) {
    this.muted = muted;
    this.syncMasterGain();
  }

  /**
   * Sets normalized volume [0, 1].
   * @param {number} volume
   */
  setVolume(volume) {
    this.volume = Math.max(0, Math.min(1, volume));
    this.syncMasterGain();
  }

  syncMasterGain() {
    if (!this.ctx || !this.masterGain) return;
    const target = this.muted ? 0 : this.volume;
    this.masterGain.gain.setTargetAtTime(target, this.ctx.currentTime, 0.03);
  }

  /**
   * Updates continuous engine, drift, and nitro synthesis parameters.
   * @param {{speedRatio: number, drifting: boolean, nitroActive: boolean, active: boolean}} state
   */
  updateContinuous({speedRatio, drifting, nitroActive, active}) {
    if (!this.initialized || !this.ctx) return;
    const now = this.ctx.currentTime;

    if (!active) {
      this.engineGain.gain.setTargetAtTime(0, now, 0.08);
      this.driftGain.gain.setTargetAtTime(0, now, 0.06);
      this.nitroGain.gain.setTargetAtTime(0, now, 0.06);
      return;
    }

    const gearRatio = (speedRatio * 4.2) % 1;
    const baseFreq = 58 + speedRatio * 135 + gearRatio * 34 + (nitroActive ? 35 : 0);
    this.engineOsc.frequency.setTargetAtTime(baseFreq, now, 0.04);
    this.subOsc.frequency.setTargetAtTime(baseFreq * 0.5, now, 0.04);
    this.engineGain.gain.setTargetAtTime(0.08 + speedRatio * 0.12, now, 0.06);

    this.driftGain.gain.setTargetAtTime(drifting ? 0.075 : 0, now, 0.05);
    this.nitroGain.gain.setTargetAtTime(nitroActive ? 0.14 : 0, now, 0.05);
  }

  /**
   * Plays a short tonal cue (countdown beep, lap chime, or victory chord).
   * @param {number} freq Frequency in Hz.
   * @param {number} duration Duration in seconds.
   * @param {OscillatorType} type Waveform type.
   * @param {number} gain Peak volume.
   */
  playTone(freq, duration = 0.14, type = 'sine', gain = 0.18) {
    if (!this.initialized || !this.ctx || this.muted) return;
    const now = this.ctx.currentTime;
    const osc = this.ctx.createOscillator();
    const env = this.ctx.createGain();
    osc.type = type;
    osc.frequency.setValueAtTime(freq, now);
    env.gain.setValueAtTime(0.0001, now);
    env.gain.linearRampToValueAtTime(gain, now + 0.015);
    env.gain.exponentialRampToValueAtTime(0.0001, now + duration);

    osc.connect(env);
    env.connect(this.masterGain);
    osc.start(now);
    osc.stop(now + duration + 0.02);
  }

  playCountdown(go = false) {
    this.playTone(go ? 880 : 440, go ? 0.3 : 0.14, 'triangle', 0.22);
  }

  playLapChime() {
    this.playTone(587.33, 0.12, 'triangle', 0.18);
    setTimeout(() => this.playTone(880, 0.22, 'triangle', 0.2), 110);
  }

  playCollision() {
    this.playTone(115, 0.16, 'sawtooth', 0.22);
  }

  playFinishFanfare() {
    const notes = [523.25, 659.25, 783.99, 1046.5];
    notes.forEach((freq, i) => {
      setTimeout(() => this.playTone(freq, 0.24, 'triangle', 0.2), i * 110);
    });
  }
}
