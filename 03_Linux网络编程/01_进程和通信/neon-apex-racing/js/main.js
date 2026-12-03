/**
 * @fileoverview Main application coordinator for APEX DRIFT.
 * Connects RaceEngine, RaceRenderer, RaceAudio, HUD Custom Properties, and Native Dialogs.
 */

import {RaceAudio} from './audio.js';
import {formatTime, RaceEngine} from './engine.js';
import {RaceRenderer} from './renderer.js';
import {TRACK_CONFIGS} from './tracks.js';
import {
  initModernOverlayFallbacks,
  InputController,
  observeStageVisibility,
} from './ui.js';

function bootstrap() {
  initModernOverlayFallbacks();

  const canvas = document.getElementById('game-canvas');
  const stageEl = document.getElementById('race-stage');
  const startOverlay = document.getElementById('start-overlay');
  const startTrackBadge = document.getElementById('start-track-badge');
  const startTrackDesc = document.getElementById('start-track-desc');
  const stageBanner = document.getElementById('stage-banner');
  const srAnnouncer = document.getElementById('sr-announcer');

  // HUD telemetry nodes
  const hudSpeedCard = document.getElementById('hud-speed-card');
  const hudNitroCard = document.getElementById('hud-nitro-card');
  const hudSpeed = document.getElementById('hud-speed');
  const hudNitro = document.getElementById('hud-nitro');
  const hudLap = document.getElementById('hud-lap');
  const hudRank = document.getElementById('hud-rank');
  const hudTime = document.getElementById('hud-time');
  const hudScore = document.getElementById('hud-score');
  const recordsTbody = document.getElementById('records-tbody');

  // Controls & dialogs
  const btnStartRace = document.getElementById('btn-start-race');
  const btnPause = document.getElementById('btn-pause');
  const btnMute = document.getElementById('btn-mute');
  const settingsDialog = document.getElementById('settings-dialog');
  const pauseDialog = document.getElementById('pause-dialog');
  const finishDialog = document.getElementById('finish-dialog');

  // Settings form fields
  const settingTrack = document.getElementById('setting-track');
  const settingDifficulty = document.getElementById('setting-difficulty');
  const settingCarColor = document.getElementById('setting-car-color');
  const settingLaps = document.getElementById('setting-laps');
  const settingLapsOut = document.getElementById('setting-laps-out');
  const settingVolume = document.getElementById('setting-volume');
  const settingVolumeOut = document.getElementById('setting-volume-out');
  const settingReducedFx = document.getElementById('setting-reduced-fx');

  // Finish dialog outputs
  const finishSubtitle = document.getElementById('finish-subtitle');
  const finishRank = document.getElementById('finish-rank');
  const finishTime = document.getElementById('finish-time');
  const finishBestLap = document.getElementById('finish-best-lap');
  const finishScore = document.getElementById('finish-score');
  const finishRecordBadge = document.getElementById('finish-record-badge');

  const motionQuery = window.matchMedia('(prefers-reduced-motion: reduce)');
  let userReducedFx = motionQuery.matches;
  settingReducedFx.checked = userReducedFx;

  let bannerTimeout = null;
  let rafId = 0;
  let lastFrameTime = 0;
  let stageVisible = true;

  const audio = new RaceAudio();
  const renderer = new RaceRenderer(canvas);

  const announce = (text) => {
    srAnnouncer.textContent = '';
    requestAnimationFrame(() => {
      srAnnouncer.textContent = text;
    });
  };

  const showBanner = (text, durationMs = 0) => {
    clearTimeout(bannerTimeout);
    if (!text) {
      stageBanner.classList.remove('visible');
      stageBanner.textContent = '';
      return;
    }
    stageBanner.textContent = text;
    stageBanner.classList.add('visible');
    if (durationMs > 0) {
      bannerTimeout = setTimeout(() => {
        stageBanner.classList.remove('visible');
      }, durationMs);
    }
  };

  const engine = new RaceEngine({
    onBanner: showBanner,
    onCountdown: (isGo) => audio.playCountdown(isGo),
    onLap: () => audio.playLapChime(),
    onCollision: () => audio.playCollision(),
    onAnnounce: announce,
    onFinish: (result) => {
      audio.updateContinuous({speedRatio: 0, drifting: false, nitroActive: false, active: false});
      audio.playFinishFanfare();
      btnPause.disabled = true;
      renderRecordsTable();

      finishSubtitle.textContent = `您在「${result.trackName}」完成了 ${engine.settings.totalLaps} 圈角逐！`;
      finishRank.textContent = `P${result.rank} / 8`;
      finishTime.textContent = formatTime(result.totalTime);
      finishBestLap.textContent = formatTime(result.bestLapTime);
      finishScore.textContent = String(result.driftScore);
      finishRecordBadge.hidden = !result.isNewRecord;

      document.title = `完赛 P${result.rank} | APEX DRIFT`;
      announce(`完赛！最终排名第 ${result.rank} 名，总用时 ${formatTime(result.totalTime)}`);
      finishDialog.showModal();
    },
  });

  const renderRecordsTable = () => {
    const ids = ['neon-coast', 'sunset-canyon', 'alpine-apex'];
    recordsTbody.textContent = '';
    for (const id of ids) {
      const cfg = TRACK_CONFIGS[id];
      const rec = engine.records[id];
      const tr = document.createElement('tr');

      const th = document.createElement('th');
      th.scope = 'row';
      th.textContent = cfg.name;

      const tdTime = document.createElement('td');
      tdTime.className = 'hud-mono';
      tdTime.textContent = rec ? formatTime(rec.bestTime) : '--:--.--';

      const tdRank = document.createElement('td');
      tdRank.textContent = rec ? `P${rec.bestRank}` : '--';

      const tdScore = document.createElement('td');
      tdScore.className = 'hud-mono';
      tdScore.textContent = rec ? String(rec.bestScore) : '0';

      tr.append(th, tdTime, tdRank, tdScore);
      recordsTbody.appendChild(tr);
    }
  };

  const syncStartCard = () => {
    const cfg = engine.track.config;
    startTrackBadge.textContent = cfg.badge;
    startTrackDesc.textContent = cfg.description;
    settingTrack.value = cfg.id;
    const radio = document.querySelector(`input[name="quick-track"][value="${cfg.id}"]`);
    if (radio instanceof HTMLInputElement) {
      radio.checked = true;
    }
  };

  const startRace = () => {
    audio.unlock();
    startOverlay.hidden = true;
    btnPause.disabled = false;
    btnPause.textContent = '暂停';
    document.title = `竞速中 · ${engine.track.config.name} | APEX DRIFT`;
    engine.startRace();
    ensureLoopRunning();
  };

  const openPause = () => {
    if (engine.pause()) {
      btnPause.textContent = '继续';
      audio.updateContinuous({speedRatio: 0, drifting: false, nitroActive: false, active: false});
      if (!pauseDialog.open) {
        pauseDialog.showModal();
      }
    }
  };

  const resumeRace = () => {
    if (engine.resume()) {
      btnPause.textContent = '暂停';
      lastFrameTime = performance.now();
      ensureLoopRunning();
    }
  };

  const returnToMenu = () => {
    engine.returnToMenu();
    audio.updateContinuous({speedRatio: 0, drifting: false, nitroActive: false, active: false});
    startOverlay.hidden = false;
    btnPause.disabled = true;
    btnPause.textContent = '暂停';
    document.title = 'APEX DRIFT | 现代 Web 极速赛车';
    syncStartCard();
  };

  const input = new InputController({
    onPauseToggle: () => {
      if (engine.phase === 'racing' || engine.phase === 'countdown') {
        openPause();
      } else if (engine.phase === 'paused' && pauseDialog.open) {
        pauseDialog.close('resume');
      }
    },
    onQuickRestart: () => {
      if (engine.phase === 'racing' || engine.phase === 'countdown') {
        startRace();
      }
    },
  });

  // Quick track radio selection on start screen
  for (const radio of document.querySelectorAll('input[name="quick-track"]')) {
    radio.addEventListener('change', (e) => {
      if (e.target instanceof HTMLInputElement && e.target.checked) {
        engine.applySettings({trackId: e.target.value});
        syncStartCard();
      }
    });
  }

  btnStartRace.addEventListener('click', startRace);

  btnPause.addEventListener('click', () => {
    if (engine.phase === 'paused') {
      resumeRace();
    } else {
      openPause();
    }
  });

  btnMute.addEventListener('click', () => {
    audio.unlock();
    const nextMuted = !audio.muted;
    audio.setMuted(nextMuted);
    btnMute.setAttribute('aria-pressed', String(nextMuted));
    btnMute.textContent = nextMuted ? '音效：关' : '音效：开';
    announce(nextMuted ? '已静音' : '已开启音效');
  });

  // Settings range live outputs
  settingLaps.addEventListener('input', () => {
    settingLapsOut.textContent = settingLaps.value;
  });
  settingVolume.addEventListener('input', () => {
    settingVolumeOut.textContent = `${settingVolume.value}%`;
  });

  // Pause automatically if user opens Settings mid-race
  document.getElementById('btn-settings').addEventListener('click', () => {
    if (engine.phase === 'racing' || engine.phase === 'countdown') {
      engine.pause();
      btnPause.textContent = '继续';
    }
  });

  // Native <dialog> close handlers (ALWAYS reset dialog.returnValue = '' per guidance!)
  settingsDialog.addEventListener('close', () => {
    const action = settingsDialog.returnValue;
    settingsDialog.returnValue = '';

    if (action === 'apply') {
      const prevTrack = engine.settings.trackId;
      const nextTrack = settingTrack.value;
      const nextLaps = Number(settingLaps.value) || 3;
      audio.setVolume(Number(settingVolume.value) / 100);
      userReducedFx = settingReducedFx.checked;

      engine.applySettings({
        trackId: nextTrack,
        difficulty: settingDifficulty.value,
        carColor: settingCarColor.value,
        totalLaps: nextLaps,
      });
      syncStartCard();

      if (prevTrack !== nextTrack || engine.phase === 'paused') {
        returnToMenu();
      }
      announce('设置已应用');
    } else if (engine.phase === 'paused') {
      resumeRace();
    }
  });

  pauseDialog.addEventListener('close', () => {
    const action = pauseDialog.returnValue;
    pauseDialog.returnValue = '';

    if (action === 'restart') {
      startRace();
    } else if (action === 'menu') {
      returnToMenu();
    } else {
      // 'resume' or '' (Esc)
      resumeRace();
    }
  });

  finishDialog.addEventListener('close', () => {
    const action = finishDialog.returnValue;
    finishDialog.returnValue = '';

    if (action === 'restart') {
      startRace();
    } else {
      returnToMenu();
    }
  });

  // ResizeObserver for crisp HiDPI canvas without layout thrashing
  if ('ResizeObserver' in window) {
    const ro = new ResizeObserver(() => renderer.resize());
    ro.observe(stageEl);
  } else {
    window.addEventListener('resize', () => renderer.resize(), {passive: true});
  }

  // Respect live OS reduced-motion preference updates
  motionQuery.addEventListener('change', (e) => {
    userReducedFx = e.matches;
    settingReducedFx.checked = userReducedFx;
  });

  // Pause rendering & simulation automatically when off-screen or background tab
  observeStageVisibility(stageEl, (visible) => {
    stageVisible = visible;
    if (!visible) {
      if (rafId) {
        cancelAnimationFrame(rafId);
        rafId = 0;
      }
      if (engine.phase === 'racing') {
        openPause();
      }
      audio.updateContinuous({speedRatio: 0, drifting: false, nitroActive: false, active: false});
    } else {
      lastFrameTime = performance.now();
      ensureLoopRunning();
    }
  });

  // Throttled HUD DOM sync (~15Hz) using CSS Custom Properties to avoid per-frame DOM thrash
  let hudAccum = 0;
  const syncHud = (snapshot) => {
    const p = snapshot.player;
    const kmh = Math.round(p.speed * 0.021);
    hudSpeed.textContent = String(kmh);
    hudNitro.textContent = String(Math.round(p.nitro * 100));
    hudLap.textContent = `${p.lap} / ${snapshot.totalLaps}`;
    hudRank.textContent = `P${p.rank} / 8`;
    hudTime.textContent = formatTime(p.totalTime);
    hudScore.textContent = String(p.driftScore);

    hudSpeedCard.style.setProperty('--speed-ratio', Math.min(1, p.speedRatio).toFixed(3));
    hudNitroCard.style.setProperty('--nitro-ratio', Math.min(1, p.nitro).toFixed(3));
  };

  const frame = (now) => {
    rafId = 0;
    if (!stageVisible) return;

    const dt = Math.min(0.05, Math.max(0.001, (now - lastFrameTime) / 1000));
    lastFrameTime = now;

    const controls = input.readState();
    engine.update(dt, controls);

    const snapshot = engine.getSnapshot();
    const reducedFx = userReducedFx || motionQuery.matches;
    renderer.render(snapshot, reducedFx);

    audio.updateContinuous({
      speedRatio: snapshot.player.speedRatio,
      drifting: snapshot.player.drifting,
      nitroActive: snapshot.player.nitroActive,
      active: snapshot.phase === 'racing',
    });

    hudAccum += dt;
    if (hudAccum >= 0.066) {
      hudAccum = 0;
      syncHud(snapshot);
    }

    rafId = requestAnimationFrame(frame);
  };

  const ensureLoopRunning = () => {
    if (!rafId && stageVisible) {
      lastFrameTime = performance.now();
      rafId = requestAnimationFrame(frame);
    }
  };

  // Initial render
  syncStartCard();
  renderRecordsTable();
  syncHud(engine.getSnapshot());
  ensureLoopRunning();
}

bootstrap();
