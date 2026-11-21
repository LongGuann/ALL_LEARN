/**
 * @fileoverview Track blueprints, car liveries, and difficulty presets for APEX DRIFT.
 * Procedural road segment builder generates smooth curves, elevation hills, and scenery.
 */

export const SEGMENT_LENGTH = 200;
export const RUMBLE_LENGTH = 3;
export const ROAD_WIDTH = 2100;

/** @type {Record<string, {name: string, body: string, accent: string, stripe: string}>} */
export const CAR_LIVERIES = {
  crimson: {
    name: '炽焰红',
    body: '#e11d48',
    accent: '#fb7185',
    stripe: '#fff1f2',
  },
  cyan: {
    name: '电光青',
    body: '#06b6d4',
    accent: '#67e8f9',
    stripe: '#ecfeff',
  },
  gold: {
    name: '流光金',
    body: '#f59e0b',
    accent: '#fde68a',
    stripe: '#fffbeb',
  },
  violet: {
    name: '星云紫',
    body: '#7c3aed',
    accent: '#c4b5fd',
    stripe: '#f5f3ff',
  },
};

/** @type {Record<string, {label: string, rivalSpeedFactor: number, rivalAggression: number}>} */
export const DIFFICULTY_PRESETS = {
  rookie: {
    label: '新手',
    rivalSpeedFactor: 0.74,
    rivalAggression: 0.4,
  },
  pro: {
    label: '专业',
    rivalSpeedFactor: 0.87,
    rivalAggression: 0.7,
  },
  apex: {
    label: '巅峰',
    rivalSpeedFactor: 0.96,
    rivalAggression: 1.0,
  },
};

/**
 * Track theme and geometric section specifications.
 */
export const TRACK_CONFIGS = {
  'neon-coast': {
    id: 'neon-coast',
    badge: '赛道 1 · 霓虹海岸',
    name: '霓虹海岸',
    description: '沿夜色海滨高速狂飙，宽阔弯道搭配霓虹龙门，利用漂移充能全力超车！',
    palette: {
      skyTop: '#081028',
      skyBottom: '#1c2b59',
      sunColor: '#38bdf8',
      horizonGlow: 'rgba(34, 211, 238, 0.35)',
      mountainFar: '#121d42',
      mountainNear: '#1b2b5c',
      grassLight: '#0c233a',
      grassDark: '#091a2d',
      roadLight: '#283044',
      roadDark: '#232a3d',
      rumbleLight: '#22d3ee',
      rumbleDark: '#f43f5e',
      laneColor: '#cbd5e1',
      propType: 'palm-neon',
    },
    sections: [
      {enter: 12, hold: 35, leave: 12, curve: 0, hill: 0},
      {enter: 18, hold: 40, leave: 18, curve: 2.4, hill: 18},
      {enter: 15, hold: 28, leave: 15, curve: -1.8, hill: -14},
      {enter: 12, hold: 36, leave: 12, curve: 0, hill: 22},
      {enter: 20, hold: 45, leave: 20, curve: -3.2, hill: -26},
      {enter: 14, hold: 25, leave: 14, curve: 2.8, hill: 16},
      {enter: 16, hold: 34, leave: 16, curve: -2.2, hill: -10},
      {enter: 18, hold: 42, leave: 18, curve: 3.0, hill: 20},
      {enter: 14, hold: 38, leave: 14, curve: 0, hill: -26},
    ],
  },
  'sunset-canyon': {
    id: 'sunset-canyon',
    badge: '赛道 2 · 落日峡谷',
    name: '落日峡谷',
    description: '穿梭在炽热黄昏的红岩峡谷之中，连绵起伏的坡道极具速度飞跃感！',
    palette: {
      skyTop: '#241133',
      skyBottom: '#d95b43',
      sunColor: '#fde047',
      horizonGlow: 'rgba(251, 146, 60, 0.45)',
      mountainFar: '#4c1d3d',
      mountainNear: '#7c2d3b',
      grassLight: '#6b3326',
      grassDark: '#59281d',
      roadLight: '#36323a',
      roadDark: '#2e2a31',
      rumbleLight: '#fb923c',
      rumbleDark: '#fef3c7',
      laneColor: '#fde68a',
      propType: 'canyon',
    },
    sections: [
      {enter: 10, hold: 30, leave: 10, curve: 0, hill: 10},
      {enter: 18, hold: 35, leave: 18, curve: -2.8, hill: 36},
      {enter: 16, hold: 28, leave: 16, curve: 3.1, hill: -38},
      {enter: 14, hold: 30, leave: 14, curve: 1.5, hill: 30},
      {enter: 20, hold: 42, leave: 20, curve: -3.8, hill: -32},
      {enter: 14, hold: 26, leave: 14, curve: 3.4, hill: 28},
      {enter: 16, hold: 36, leave: 16, curve: -2.5, hill: -24},
      {enter: 15, hold: 38, leave: 15, curve: 2.2, hill: 18},
      {enter: 12, hold: 34, leave: 12, curve: 0, hill: -28},
    ],
  },
  'alpine-apex': {
    id: 'alpine-apex',
    badge: '赛道 3 · 极光山道',
    name: '极光山道',
    description: '极夜星空下的高难度山岳赛道，连续高弧度发卡弯考验精准刹车与漂移控车！',
    palette: {
      skyTop: '#040b18',
      skyBottom: '#0f3d4c',
      sunColor: '#5eead4',
      horizonGlow: 'rgba(45, 212, 191, 0.35)',
      mountainFar: '#0b2239',
      mountainNear: '#153954',
      grassLight: '#1c3b4d',
      grassDark: '#152e3d',
      roadLight: '#232c38',
      roadDark: '#1d2530',
      rumbleLight: '#5eead4',
      rumbleDark: '#f8fafc',
      laneColor: '#99f6e4',
      propType: 'pine',
    },
    sections: [
      {enter: 10, hold: 28, leave: 10, curve: 0, hill: 0},
      {enter: 18, hold: 36, leave: 18, curve: 4.1, hill: 26},
      {enter: 16, hold: 30, leave: 16, curve: -4.2, hill: -20},
      {enter: 12, hold: 24, leave: 12, curve: 3.6, hill: 28},
      {enter: 18, hold: 40, leave: 18, curve: -4.4, hill: -34},
      {enter: 14, hold: 24, leave: 14, curve: 4.0, hill: 22},
      {enter: 16, hold: 34, leave: 16, curve: -3.5, hill: -22},
      {enter: 16, hold: 32, leave: 16, curve: 3.2, hill: 18},
      {enter: 12, hold: 36, leave: 12, curve: 0, hill: -18},
    ],
  },
};

/**
 * Cosine ease-in-out interpolation for smooth road geometry transitions.
 * @param {number} a Start value.
 * @param {number} b End value.
 * @param {number} percent Normalized progress [0, 1].
 * @return {number}
 */
function easeInOut(a, b, percent) {
  return a + (b - a) * (-Math.cos(percent * Math.PI) / 2 + 0.5);
}

/**
 * Quadratic ease-in helper.
 * @param {number} a
 * @param {number} b
 * @param {number} percent
 * @return {number}
 */
function easeIn(a, b, percent) {
  return a + (b - a) * (percent * percent);
}

/**
 * Builds the complete circular array of road segments for a given track ID.
 * @param {string} trackId
 * @return {{config: object, segments: Array<object>, trackLength: number}}
 */
export function buildTrack(trackId) {
  const config = TRACK_CONFIGS[trackId] ?? TRACK_CONFIGS['neon-coast'];
  const segments = [];
  let lastY = 0;

  /**
   * Appends a single road segment.
   * @param {number} curve
   * @param {number} y
   */
  function addSegment(curve, y) {
    const index = segments.length;
    const isAlt = Math.floor(index / RUMBLE_LENGTH) % 2 === 1;
    const props = [];

    // Place roadside scenery rhythmically
    if (index % 7 === 0) {
      props.push({
        type: config.palette.propType,
        offset: -1.42 - (index % 3) * 0.14,
        scale: 1 + (index % 4) * 0.08,
      });
      props.push({
        type: config.palette.propType,
        offset: 1.42 + ((index + 1) % 3) * 0.14,
        scale: 1 + ((index + 2) % 4) * 0.08,
      });
    }

    // Neon/racing speed gates & chevron boards on sharper bends
    if (index > 10 && index % 65 === 0) {
      props.push({type: 'gate', offset: 0, scale: 1});
    } else if (Math.abs(curve) > 2.3 && index % 10 === 0) {
      props.push({
        type: 'chevron',
        offset: curve > 0 ? -1.25 : 1.25,
        dir: curve > 0 ? 1 : -1,
        scale: 1,
      });
    }

    segments.push({
      index,
      p1: {world: {x: 0, y: lastY, z: index * SEGMENT_LENGTH}, camera: {}, screen: {}},
      p2: {world: {x: 0, y, z: (index + 1) * SEGMENT_LENGTH}, camera: {}, screen: {}},
      curve,
      isAlt,
      isFinish: index < 4,
      props,
      cars: [],
    });
    lastY = y;
  }

  for (const sec of config.sections) {
    const startY = lastY;
    const endY = startY + sec.hill * SEGMENT_LENGTH * 0.18;
    const total = sec.enter + sec.hold + sec.leave;

    for (let i = 0; i < sec.enter; i++) {
      addSegment(
        easeIn(0, sec.curve, i / sec.enter),
        easeInOut(startY, endY, i / total),
      );
    }
    for (let i = 0; i < sec.hold; i++) {
      addSegment(
        sec.curve,
        easeInOut(startY, endY, (sec.enter + i) / total),
      );
    }
    for (let i = 0; i < sec.leave; i++) {
      addSegment(
        easeInOut(sec.curve, 0, i / sec.leave),
        easeInOut(startY, endY, (sec.enter + sec.hold + i) / total),
      );
    }
  }

  // Smoothly return elevation to 0 before closing the lap loop
  const closingLen = 28;
  const startY = lastY;
  for (let i = 1; i <= closingLen; i++) {
    addSegment(0, easeInOut(startY, 0, i / closingLen));
  }

  return {
    config,
    segments,
    trackLength: segments.length * SEGMENT_LENGTH,
  };
}
