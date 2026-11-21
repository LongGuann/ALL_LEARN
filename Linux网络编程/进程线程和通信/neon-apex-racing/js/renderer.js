/**
 * @fileoverview High-performance pseudo-3D OutRun-style Canvas renderer.
 * Supports HiDPI scaling, parallax skyline, dynamic hills/curves, roadside props,
 * AI rivals, player sports car with drift smoke/sparks & nitro flame, and mini-map.
 */

import {CAR_LIVERIES, ROAD_WIDTH, SEGMENT_LENGTH} from './tracks.js';

const CAMERA_HEIGHT = 1050;
const DRAW_DISTANCE = 175;
const BASE_FOV = 100;

/**
 * Projects a 3D world point onto 2D canvas screen coordinates.
 * @param {object} p Point object with world, camera, screen sub-objects.
 * @param {number} cameraX
 * @param {number} cameraY
 * @param {number} cameraZ
 * @param {number} cameraDepth
 * @param {number} width
 * @param {number} height
 */
function projectPoint(p, cameraX, cameraY, cameraZ, cameraDepth, width, height) {
  p.camera.x = p.world.x - cameraX;
  p.camera.y = p.world.y - cameraY;
  p.camera.z = p.world.z - cameraZ;
  const z = Math.max(1, p.camera.z);
  p.screen.scale = cameraDepth / z;
  p.screen.x = Math.round(width / 2 + p.screen.scale * p.camera.x * width / 2);
  p.screen.y = Math.round(height / 2 - p.screen.scale * p.camera.y * height / 2);
  p.screen.w = Math.round(p.screen.scale * ROAD_WIDTH * width / 2);
}

/**
 * Draws a filled 4-point polygon.
 */
function drawPolygon(ctx, x1, y1, x2, y2, x3, y3, x4, y4, color) {
  ctx.fillStyle = color;
  ctx.beginPath();
  ctx.moveTo(x1, y1);
  ctx.lineTo(x2, y2);
  ctx.lineTo(x3, y3);
  ctx.lineTo(x4, y4);
  ctx.closePath();
  ctx.fill();
}

export class RaceRenderer {
  /**
   * @param {HTMLCanvasElement} canvas
   */
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d', {alpha: false});
    this.width = 1280;
    this.height = 720;
    this.dpr = 1;
    this.particles = [];
    this.stars = Array.from({length: 55}, (_, i) => ({
      x: ((i * 197) % 1000) / 1000,
      y: ((i * 353) % 420) / 1000,
      size: 1 + (i % 3) * 0.7,
    }));

    this.resize();
  }

  /**
   * Resizes backing store to match CSS layout box & devicePixelRatio cleanly.
   */
  resize() {
    const rect = this.canvas.getBoundingClientRect();
    const cssWidth = Math.max(320, Math.round(rect.width || 1280));
    const cssHeight = Math.max(180, Math.round(rect.height || 720));
    const dpr = Math.min(window.devicePixelRatio || 1, 2);

    this.width = cssWidth;
    this.height = cssHeight;
    this.dpr = dpr;

    if (
      this.canvas.width !== Math.round(cssWidth * dpr) ||
      this.canvas.height !== Math.round(cssHeight * dpr)
    ) {
      this.canvas.width = Math.round(cssWidth * dpr);
      this.canvas.height = Math.round(cssHeight * dpr);
    }
    this.ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  }

  /**
   * Renders one complete frame of the race world.
   * @param {object} state Snapshot from RaceEngine.
   * @param {boolean} reducedFx Whether reduced motion/FX mode is active.
   */
  render(state, reducedFx) {
    const ctx = this.ctx;
    const width = this.width;
    const height = this.height;
    const {track, player, rivals, skyOffset, hillOffset, carColor} = state;
    const palette = track.config.palette;
    const segments = track.segments;
    const segCount = segments.length;

    // Slight dynamic FOV widening under nitro for adrenaline feel (muted if reducedFx)
    const fov = BASE_FOV + (player.nitroActive && !reducedFx ? 12 : 0);
    const cameraDepth = 1 / Math.tan((fov / 2) * Math.PI / 180);

    const baseIndex = Math.floor(player.position / SEGMENT_LENGTH) % segCount;
    const baseSegment = segments[baseIndex];
    const basePercent = (player.position % SEGMENT_LENGTH) / SEGMENT_LENGTH;

    const playerSegment = segments[Math.floor((player.position + CAMERA_HEIGHT * cameraDepth) / SEGMENT_LENGTH) % segCount];
    const playerPercent = ((player.position + CAMERA_HEIGHT * cameraDepth) % SEGMENT_LENGTH) / SEGMENT_LENGTH;
    const playerY =
      playerSegment.p1.world.y +
      (playerSegment.p2.world.y - playerSegment.p1.world.y) * playerPercent;

    const shakeX =
      !reducedFx && (player.offRoad || player.nitroActive)
        ? (Math.random() - 0.5) * (player.offRoad ? 6 : 2.5)
        : 0;
    const shakeY =
      !reducedFx && (player.offRoad || player.nitroActive)
        ? (Math.random() - 0.5) * (player.offRoad ? 5 : 2)
        : 0;

    ctx.save();
    ctx.translate(shakeX, shakeY);

    // 1. Sky, Sun/Moon & Parallax Mountains
    this.drawBackdrop(ctx, width, height, palette, skyOffset, hillOffset, playerY);

    // 2. Project & Draw Road Segments (Front-to-Back clipping + Back-to-Front sprites)
    let x = 0;
    let dx = -(baseSegment.curve * basePercent);
    let maxY = height;
    const visibleSegments = [];

    for (let n = 0; n < DRAW_DISTANCE; n++) {
      const seg = segments[(baseIndex + n) % segCount];
      const looped = seg.index < baseIndex;
      const camZ = player.position - (looped ? track.trackLength : 0);

      projectPoint(
        seg.p1,
        player.x * ROAD_WIDTH - x,
        playerY + CAMERA_HEIGHT,
        camZ,
        cameraDepth,
        width,
        height,
      );
      projectPoint(
        seg.p2,
        player.x * ROAD_WIDTH - x - dx,
        playerY + CAMERA_HEIGHT,
        camZ,
        cameraDepth,
        width,
        height,
      );

      x += dx;
      dx += seg.curve;

      seg.clip = maxY;
      if (
        seg.p1.camera.z <= cameraDepth ||
        seg.p2.screen.y >= seg.p1.screen.y ||
        seg.p2.screen.y >= maxY
      ) {
        continue;
      }

      this.drawRoadSegment(ctx, width, seg, palette);
      maxY = seg.p2.screen.y;
      visibleSegments.push(seg);
    }

    // 3. Draw Roadside Props & AI Rival Cars Back-to-Front
    for (let i = visibleSegments.length - 1; i >= 0; i--) {
      const seg = visibleSegments[i];
      const spriteScale = seg.p1.screen.scale;
      const spriteX = seg.p1.screen.x;
      const spriteY = seg.p1.screen.y;
      const roadW = seg.p1.screen.w;

      // Roadside scenery props
      for (const prop of seg.props) {
        this.drawProp(ctx, prop, spriteX, spriteY, roadW, spriteScale, seg.clip, palette);
      }

      // Rival cars currently occupying this segment
      for (const rival of seg.cars) {
        const percent = (rival.z % SEGMENT_LENGTH) / SEGMENT_LENGTH;
        const rScale = seg.p1.screen.scale + (seg.p2.screen.scale - seg.p1.screen.scale) * percent;
        const rX =
          seg.p1.screen.x +
          (seg.p2.screen.x - seg.p1.screen.x) * percent +
          rScale * rival.offset * ROAD_WIDTH * width / 2;
        const rY = seg.p1.screen.y + (seg.p2.screen.y - seg.p1.screen.y) * percent;
        this.drawRivalCar(ctx, rX, rY, rScale * width * 0.36, seg.clip, rival);
      }
    }

    // 4. Particles (drift smoke, sparks, nitro embers)
    this.updateAndDrawParticles(ctx, width, height, player, reducedFx);

    // 5. Player Sports Car
    this.drawPlayerCar(ctx, width, height, player, carColor, reducedFx);

    // 6. Subtle Nitro Speed Lines (only when reducedFx is false)
    if (!reducedFx && player.speedRatio > 0.78) {
      this.drawSpeedLines(ctx, width, height, player.speedRatio, player.nitroActive);
    }

    ctx.restore();

    // 7. Compact In-Canvas Track Radar & Slipstream Indicator
    this.drawMiniRadar(ctx, width, height, state);
  }

  drawBackdrop(ctx, width, height, palette, skyOffset, hillOffset, playerY) {
    const horizonY = Math.round(height * 0.52 + Math.max(-45, Math.min(45, playerY * 0.004)));

    // Sky gradient
    const skyGrad = ctx.createLinearGradient(0, 0, 0, horizonY);
    skyGrad.addColorStop(0, palette.skyTop);
    skyGrad.addColorStop(1, palette.skyBottom);
    ctx.fillStyle = skyGrad;
    ctx.fillRect(0, 0, width, horizonY + 2);

    // Stars for dark tracks
    ctx.fillStyle = 'rgba(255, 255, 255, 0.75)';
    for (const s of this.stars) {
      const sx = ((s.x - skyOffset * 0.08) % 1 + 1) % 1 * width;
      const sy = s.y * horizonY;
      ctx.fillRect(sx, sy, s.size, s.size);
    }

    // Sun / Neon Moon disc
    const sunX = (((0.66 - skyOffset * 0.14) % 1) + 1) % 1 * width;
    const sunY = horizonY - height * 0.14;
    const sunR = Math.min(width, height) * 0.085;
    const glow = ctx.createRadialGradient(sunX, sunY, sunR * 0.2, sunX, sunY, sunR * 2.8);
    glow.addColorStop(0, palette.horizonGlow);
    glow.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = glow;
    ctx.beginPath();
    ctx.arc(sunX, sunY, sunR * 2.8, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = palette.sunColor;
    ctx.beginPath();
    ctx.arc(sunX, sunY, sunR, 0, Math.PI * 2);
    ctx.fill();

    // Far mountains silhouette
    this.drawMountainLayer(ctx, width, horizonY, height * 0.19, hillOffset * 0.35, palette.mountainFar, 7);
    // Near mountains silhouette
    this.drawMountainLayer(ctx, width, horizonY, height * 0.11, hillOffset * 0.7, palette.mountainNear, 11);

    // Ground base fill below horizon
    ctx.fillStyle = palette.grassDark;
    ctx.fillRect(0, horizonY, width, height - horizonY);
  }

  drawMountainLayer(ctx, width, horizonY, maxH, offset, color, peaks) {
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.moveTo(0, horizonY + 2);
    const step = width / peaks;
    const shift = ((offset % 1) + 1) % 1 * width;
    for (let i = -2; i <= peaks + 2; i++) {
      const px = i * step - shift % step;
      const seed = Math.abs(Math.sin((i + Math.floor(shift / step)) * 1.73));
      const py = horizonY - maxH * (0.28 + seed * 0.72);
      ctx.lineTo(px, py);
    }
    ctx.lineTo(width, horizonY + 2);
    ctx.closePath();
    ctx.fill();
  }

  drawRoadSegment(ctx, width, seg, palette) {
    const x1 = seg.p1.screen.x;
    const y1 = seg.p1.screen.y;
    const w1 = seg.p1.screen.w;
    const x2 = seg.p2.screen.x;
    const y2 = seg.p2.screen.y;
    const w2 = seg.p2.screen.w;

    const r1 = w1 * 0.13;
    const r2 = w2 * 0.13;
    const l1 = w1 * 0.025;
    const l2 = w2 * 0.025;

    // Grass / Terrain strip
    ctx.fillStyle = seg.isAlt ? palette.grassLight : palette.grassDark;
    ctx.fillRect(0, y2, width, y1 - y2 + 1);

    // Rumble strips (kerbs)
    const rumbleColor = seg.isAlt ? palette.rumbleLight : palette.rumbleDark;
    drawPolygon(ctx, x1 - w1 - r1, y1, x1 - w1, y1, x2 - w2, y2, x2 - w2 - r2, y2, rumbleColor);
    drawPolygon(ctx, x1 + w1 + r1, y1, x1 + w1, y1, x2 + w2, y2, x2 + w2 + r2, y2, rumbleColor);

    // Asphalt road surface
    const roadColor = seg.isFinish
      ? seg.index % 2 === 0
        ? '#f8fafc'
        : '#0f172a'
      : seg.isAlt
        ? palette.roadLight
        : palette.roadDark;
    drawPolygon(ctx, x1 - w1, y1, x1 + w1, y1, x2 + w2, y2, x2 - w2, y2, roadColor);

    // 3-lane dashed markings
    if (seg.isAlt && !seg.isFinish) {
      const lanes = 3;
      const laneW1 = (w1 * 2) / lanes;
      const laneW2 = (w2 * 2) / lanes;
      let laneX1 = x1 - w1 + laneW1;
      let laneX2 = x2 - w2 + laneW2;
      for (let lane = 1; lane < lanes; lane++, laneX1 += laneW1, laneX2 += laneW2) {
        drawPolygon(
          ctx,
          laneX1 - l1 / 2,
          y1,
          laneX1 + l1 / 2,
          y1,
          laneX2 + l2 / 2,
          y2,
          laneX2 - l2 / 2,
          y2,
          palette.laneColor,
        );
      }
    }
  }

  drawProp(ctx, prop, roadX, roadY, roadW, scale, clipY, palette) {
    if (roadY <= 0) return;

    if (prop.type === 'gate') {
      const gateH = roadW * 0.92;
      const topY = roadY - gateH;
      if (topY > clipY) return;
      ctx.save();
      ctx.beginPath();
      ctx.rect(0, 0, this.width, clipY);
      ctx.clip();

      const pillarW = Math.max(2, roadW * 0.08);
      ctx.fillStyle = '#0f172a';
      ctx.fillRect(roadX - roadW * 1.12, topY, pillarW, gateH);
      ctx.fillRect(roadX + roadW * 1.12 - pillarW, topY, pillarW, gateH);

      // Overhead banner arch
      const bannerH = Math.max(4, roadW * 0.18);
      ctx.fillStyle = palette.rumbleLight;
      ctx.fillRect(roadX - roadW * 1.12, topY, roadW * 2.24, bannerH);
      ctx.fillStyle = '#090d16';
      ctx.fillRect(roadX - roadW * 1.02, topY + bannerH * 0.22, roadW * 2.04, bannerH * 0.56);
      ctx.restore();
      return;
    }

    const px = roadX + prop.offset * roadW;
    const h = Math.max(4, roadW * 0.65 * prop.scale);
    const w = Math.max(3, h * 0.42);
    if (roadY - h > clipY) return;

    ctx.save();
    ctx.beginPath();
    ctx.rect(0, 0, this.width, clipY);
    ctx.clip();

    if (prop.type === 'chevron') {
      const boardW = Math.max(6, roadW * 0.24);
      const boardH = Math.max(5, boardW * 0.72);
      const postH = boardH * 0.9;
      ctx.fillStyle = '#334155';
      ctx.fillRect(px - boardW * 0.1, roadY - postH, boardW * 0.2, postH);
      ctx.fillStyle = '#facc15';
      ctx.fillRect(px - boardW / 2, roadY - postH - boardH, boardW, boardH);
      ctx.fillStyle = '#0f172a';
      ctx.beginPath();
      const midY = roadY - postH - boardH / 2;
      const d = prop.dir;
      ctx.moveTo(px - d * boardW * 0.24, midY - boardH * 0.3);
      ctx.lineTo(px + d * boardW * 0.26, midY);
      ctx.lineTo(px - d * boardW * 0.24, midY + boardH * 0.3);
      ctx.closePath();
      ctx.fill();
    } else if (prop.type === 'palm-neon') {
      // Cyberpunk light pylon + stylized palm crown
      ctx.fillStyle = '#1e293b';
      ctx.fillRect(px - w * 0.12, roadY - h, w * 0.24, h);
      ctx.fillStyle = palette.rumbleLight;
      ctx.fillRect(px - w * 0.05, roadY - h * 0.85, w * 0.1, h * 0.65);
      ctx.fillStyle = '#0ea5e9';
      ctx.beginPath();
      ctx.ellipse(px, roadY - h, w * 0.95, h * 0.16, 0, 0, Math.PI * 2);
      ctx.fill();
    } else if (prop.type === 'canyon') {
      // Desert rock spire / cactus
      ctx.fillStyle = '#9a3412';
      ctx.beginPath();
      ctx.moveTo(px - w * 0.55, roadY);
      ctx.lineTo(px - w * 0.22, roadY - h * 0.88);
      ctx.lineTo(px + w * 0.25, roadY - h);
      ctx.lineTo(px + w * 0.6, roadY);
      ctx.closePath();
      ctx.fill();
    } else {
      // Snow-tipped alpine pine
      ctx.fillStyle = '#475569';
      ctx.fillRect(px - w * 0.1, roadY - h * 0.28, w * 0.2, h * 0.28);
      ctx.fillStyle = '#0f766e';
      ctx.beginPath();
      ctx.moveTo(px, roadY - h);
      ctx.lineTo(px - w * 0.65, roadY - h * 0.2);
      ctx.lineTo(px + w * 0.65, roadY - h * 0.2);
      ctx.closePath();
      ctx.fill();
      ctx.fillStyle = '#e2e8f0';
      ctx.beginPath();
      ctx.moveTo(px, roadY - h);
      ctx.lineTo(px - w * 0.26, roadY - h * 0.68);
      ctx.lineTo(px + w * 0.26, roadY - h * 0.68);
      ctx.closePath();
      ctx.fill();
    }

    ctx.restore();
  }

  drawRivalCar(ctx, x, y, w, clipY, rival) {
    if (w < 6) return;
    const h = w * 0.56;
    if (y - h > clipY) return;

    ctx.save();
    ctx.beginPath();
    ctx.rect(0, 0, this.width, clipY);
    ctx.clip();

    // Ground shadow
    ctx.fillStyle = 'rgba(0, 0, 0, 0.42)';
    ctx.beginPath();
    ctx.ellipse(x, y - h * 0.04, w * 0.56, h * 0.15, 0, 0, Math.PI * 2);
    ctx.fill();

    // Tires
    ctx.fillStyle = '#0b0f19';
    ctx.fillRect(x - w * 0.46, y - h * 0.34, w * 0.18, h * 0.34);
    ctx.fillRect(x + w * 0.28, y - h * 0.34, w * 0.18, h * 0.34);

    // Lower body
    ctx.fillStyle = rival.color;
    ctx.beginPath();
    ctx.roundRect(x - w * 0.44, y - h * 0.68, w * 0.88, h * 0.48, Math.max(2, w * 0.08));
    ctx.fill();

    // Cabin canopy
    ctx.fillStyle = '#0f172a';
    ctx.beginPath();
    ctx.moveTo(x - w * 0.3, y - h * 0.66);
    ctx.lineTo(x - w * 0.2, y - h * 0.96);
    ctx.lineTo(x + w * 0.2, y - h * 0.96);
    ctx.lineTo(x + w * 0.3, y - h * 0.66);
    ctx.closePath();
    ctx.fill();

    // Tail lights
    ctx.fillStyle = '#ff2a55';
    ctx.fillRect(x - w * 0.38, y - h * 0.56, w * 0.18, h * 0.12);
    ctx.fillRect(x + w * 0.2, y - h * 0.56, w * 0.18, h * 0.12);

    ctx.restore();
  }

  drawPlayerCar(ctx, width, height, player, carColor, reducedFx) {
    const livery = CAR_LIVERIES[carColor] ?? CAR_LIVERIES.crimson;
    const carW = Math.min(width * 0.23, 250);
    const carH = carW * 0.54;
    const bounce = !reducedFx ? Math.sin(player.position * 0.025) * player.speedRatio * 2.2 : 0;
    const cx = width * 0.5 + player.driftAngle * 24;
    const cy = height * 0.9 + bounce;

    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(player.steer * 0.065 + player.driftAngle * 0.085);

    // Ground shadow
    ctx.fillStyle = 'rgba(0, 0, 0, 0.55)';
    ctx.beginPath();
    ctx.ellipse(0, -carH * 0.05, carW * 0.54, carH * 0.17, 0, 0, Math.PI * 2);
    ctx.fill();

    // Rear tires
    ctx.fillStyle = '#090d16';
    ctx.beginPath();
    ctx.roundRect(-carW * 0.48, -carH * 0.38, carW * 0.2, carH * 0.38, 6);
    ctx.roundRect(carW * 0.28, -carH * 0.38, carW * 0.2, carH * 0.38, 6);
    ctx.fill();

    // Diffuser & exhaust
    ctx.fillStyle = '#1e293b';
    ctx.fillRect(-carW * 0.28, -carH * 0.24, carW * 0.56, carH * 0.16);

    // Nitro exhaust flames
    if (player.nitroActive) {
      const flameLen = carH * (0.28 + (reducedFx ? 0.05 : Math.random() * 0.18));
      const flameGrad = ctx.createLinearGradient(0, -carH * 0.12, 0, flameLen);
      flameGrad.addColorStop(0, '#ffffff');
      flameGrad.addColorStop(0.35, '#38bdf8');
      flameGrad.addColorStop(1, 'rgba(168, 85, 247, 0)');
      ctx.fillStyle = flameGrad;
      ctx.beginPath();
      ctx.ellipse(-carW * 0.14, -carH * 0.08 + flameLen * 0.4, carW * 0.065, flameLen * 0.55, 0, 0, Math.PI * 2);
      ctx.ellipse(carW * 0.14, -carH * 0.08 + flameLen * 0.4, carW * 0.065, flameLen * 0.55, 0, 0, Math.PI * 2);
      ctx.fill();
    }

    // Main sculpted chassis
    ctx.fillStyle = livery.body;
    ctx.beginPath();
    ctx.moveTo(-carW * 0.46, -carH * 0.22);
    ctx.lineTo(-carW * 0.42, -carH * 0.64);
    ctx.lineTo(-carW * 0.26, -carH * 0.78);
    ctx.lineTo(carW * 0.26, -carH * 0.78);
    ctx.lineTo(carW * 0.42, -carH * 0.64);
    ctx.lineTo(carW * 0.46, -carH * 0.22);
    ctx.closePath();
    ctx.fill();

    // Center racing stripes
    ctx.fillStyle = livery.stripe;
    ctx.fillRect(-carW * 0.075, -carH * 0.76, carW * 0.055, carH * 0.52);
    ctx.fillRect(carW * 0.02, -carH * 0.76, carW * 0.055, carH * 0.52);

    // Cockpit glass
    const glassGrad = ctx.createLinearGradient(0, -carH * 1.02, 0, -carH * 0.64);
    glassGrad.addColorStop(0, '#38bdf8');
    glassGrad.addColorStop(1, '#0f172a');
    ctx.fillStyle = glassGrad;
    ctx.beginPath();
    ctx.moveTo(-carW * 0.27, -carH * 0.72);
    ctx.lineTo(-carW * 0.19, -carH * 1.0);
    ctx.lineTo(carW * 0.19, -carH * 1.0);
    ctx.lineTo(carW * 0.27, -carH * 0.72);
    ctx.closePath();
    ctx.fill();

    // Rear GT wing spoiler
    ctx.fillStyle = '#0f172a';
    ctx.fillRect(-carW * 0.36, -carH * 0.83, carW * 0.05, carH * 0.18);
    ctx.fillRect(carW * 0.31, -carH * 0.83, carW * 0.05, carH * 0.18);
    ctx.fillStyle = livery.accent;
    ctx.beginPath();
    ctx.roundRect(-carW * 0.45, -carH * 0.89, carW * 0.9, carH * 0.1, 4);
    ctx.fill();

    // Rear LED taillight bar (brighter when braking)
    const brakeGlow = player.braking ? 1 : 0.65;
    ctx.fillStyle = player.braking ? '#ff1f4b' : '#f43f5e';
    ctx.shadowColor = '#f43f5e';
    ctx.shadowBlur = player.braking ? 18 : 8;
    ctx.fillRect(-carW * 0.38, -carH * 0.55, carW * 0.24, carH * 0.1);
    ctx.fillRect(carW * 0.14, -carH * 0.55, carW * 0.24, carH * 0.1);
    ctx.shadowBlur = 0;

    // Subtle brake reflection highlight
    if (brakeGlow > 0.9) {
      ctx.fillStyle = 'rgba(255, 190, 200, 0.85)';
      ctx.fillRect(-carW * 0.34, -carH * 0.53, carW * 0.16, carH * 0.04);
      ctx.fillRect(carW * 0.18, -carH * 0.53, carW * 0.16, carH * 0.04);
    }

    ctx.restore();
  }

  updateAndDrawParticles(ctx, width, height, player, reducedFx) {
    if (reducedFx) {
      this.particles.length = 0;
      return;
    }

    const carW = Math.min(width * 0.23, 250);
    const cx = width * 0.5 + player.driftAngle * 24;
    const cy = height * 0.89;

    if (player.drifting && player.speedRatio > 0.35) {
      for (const side of [-1, 1]) {
        this.particles.push({
          x: cx + side * carW * 0.36,
          y: cy - 6,
          vx: (Math.random() - 0.5) * 2.8 - player.driftAngle * 4,
          vy: 1.5 + Math.random() * 2.5,
          life: 1,
          size: 5 + Math.random() * 7,
          color: Math.random() > 0.72 ? '#facc15' : 'rgba(226, 232, 240, 0.65)',
        });
      }
    }

    for (let i = this.particles.length - 1; i >= 0; i--) {
      const p = this.particles[i];
      p.x += p.vx;
      p.y += p.vy;
      p.life -= 0.055;
      p.size += 0.35;
      if (p.life <= 0) {
        this.particles.splice(i, 1);
        continue;
      }
      ctx.globalAlpha = Math.max(0, p.life);
      ctx.fillStyle = p.color;
      ctx.beginPath();
      ctx.arc(p.x, p.y, p.size, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1;
  }

  drawSpeedLines(ctx, width, height, speedRatio, nitroActive) {
    const intensity = Math.min(1, (speedRatio - 0.78) / 0.22);
    const count = nitroActive ? 18 : 9;
    ctx.save();
    ctx.strokeStyle = nitroActive
      ? `rgba(168, 85, 247, ${0.28 * intensity})`
      : `rgba(56, 189, 248, ${0.18 * intensity})`;
    ctx.lineWidth = nitroActive ? 2.5 : 1.5;

    for (let i = 0; i < count; i++) {
      const angle = (i / count) * Math.PI * 2 + (performance.now() * 0.002);
      const r1 = Math.min(width, height) * 0.36;
      const r2 = Math.max(width, height) * 0.75;
      ctx.beginPath();
      ctx.moveTo(width / 2 + Math.cos(angle) * r1, height / 2 + Math.sin(angle) * r1);
      ctx.lineTo(width / 2 + Math.cos(angle) * r2, height / 2 + Math.sin(angle) * r2);
      ctx.stroke();
    }
    ctx.restore();
  }

  drawMiniRadar(ctx, width, height, state) {
    const pad = 16;
    const barW = Math.min(190, width * 0.22);
    const barH = 12;
    const x = width - barW - pad;
    const y = pad;

    ctx.save();
    ctx.fillStyle = 'rgba(9, 13, 22, 0.72)';
    ctx.strokeStyle = 'rgba(148, 163, 184, 0.35)';
    ctx.lineWidth = 1;
    ctx.beginPath();
    ctx.roundRect(x - 10, y - 6, barW + 20, barH + 26, 10);
    ctx.fill();
    ctx.stroke();

    // Lap progress track bar
    ctx.fillStyle = 'rgba(255, 255, 255, 0.16)';
    ctx.beginPath();
    ctx.roundRect(x, y + 4, barW, 5, 3);
    ctx.fill();

    // Rivals dots
    for (const rival of state.rivals) {
      const rx = x + (rival.z / state.track.trackLength) * barW;
      ctx.fillStyle = rival.color;
      ctx.beginPath();
      ctx.arc(rx, y + 6.5, 3.2, 0, Math.PI * 2);
      ctx.fill();
    }

    // Player dot
    const px = x + ((state.player.position % state.track.trackLength) / state.track.trackLength) * barW;
    ctx.fillStyle = '#22d3ee';
    ctx.beginPath();
    ctx.arc(px, y + 6.5, 4.6, 0, Math.PI * 2);
    ctx.fill();

    ctx.fillStyle = '#e2e8f0';
    ctx.font = '600 11px system-ui, sans-serif';
    ctx.fillText(state.player.drifting ? 'DRIFT +NITRO' : state.player.nitroActive ? 'NITRO BOOST' : 'LAP PROGRESS', x, y + 25);
    ctx.restore();
  }
}
