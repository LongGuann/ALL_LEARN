/**
 * @fileoverview Modern Web Platform UI helpers following Google Modern Web Guidance:
 * - Conditional feature-detected fallbacks for Invoker Commands, Popover, and <dialog closedby>
 * - Cross-browser top-layer exit animation fallback (canTransitionDisplay + data-closing)
 * - Efficient background processing via contentvisibilityautostatechange + visibilitychange
 * - Unified keyboard, touch pointer, and Gamepad input manager
 */

let supportsDisplayTransition;

/**
 * Probes actual discrete display transition support (guards Firefox bug 1882408).
 * @return {boolean}
 */
export function canTransitionDisplay() {
  if (supportsDisplayTransition !== undefined) return supportsDisplayTransition;
  if (!window.CSS?.supports?.('transition-behavior', 'allow-discrete') || !document.body) {
    return false;
  }
  const probe = document.createElement('div');
  probe.style.cssText = 'transition: display 1s allow-discrete !important; display: block;';
  document.body.appendChild(probe);
  getComputedStyle(probe).display;
  probe.style.display = 'none';
  supportsDisplayTransition = getComputedStyle(probe).display === 'block';
  probe.remove();
  return supportsDisplayTransition;
}

/**
 * Checks whether browser supports native top-layer exit transitions.
 * @return {boolean}
 */
export function supportsTopLayerExit() {
  return Boolean(window.CSS?.supports?.('overlay', 'auto') && canTransitionDisplay());
}

/**
 * Smoothly closes a <dialog> with progressive fallback where native overlay/display
 * discrete transitions are unavailable.
 * @param {HTMLDialogElement} dialog
 * @param {string=} returnValue
 */
export async function closeDialogSmoothly(dialog, returnValue) {
  if (!dialog.open) return;

  if (!supportsTopLayerExit()) {
    dialog.setAttribute('data-closing', '');
    const animations = dialog.getAnimations({subtree: true});
    if (animations.length > 0) {
      await Promise.race([
        Promise.allSettled(animations.map((a) => a.finished)),
        new Promise((r) => setTimeout(r, 400)),
      ]);
    }
    if (!dialog.hasAttribute('data-closing')) return;
    dialog.removeAttribute('data-closing');
  }

  dialog.close(returnValue);
}

/**
 * Installs feature-detected fallbacks required by Google Modern Web Guidance:
 * 1. Invoker Commands (`command` / `commandfor`)
 * 2. Popover API (`popover`)
 * 3. `<dialog closedby="any">` light dismiss
 */
export function initModernOverlayFallbacks() {
  // 1. Invoker Commands fallback (feature-detect on HTMLButtonElement.prototype)
  if (!('commandForElement' in HTMLButtonElement.prototype)) {
    for (const btn of document.querySelectorAll('button[commandfor][command]')) {
      btn.addEventListener('click', () => {
        const targetId = btn.getAttribute('commandfor');
        const cmd = btn.getAttribute('command');
        const target = targetId ? document.getElementById(targetId) : null;
        if (!target) return;

        if (cmd === 'show-modal' && target instanceof HTMLDialogElement && !target.open) {
          target.showModal();
        } else if (cmd === 'close' && target instanceof HTMLDialogElement && target.open) {
          closeDialogSmoothly(target, 'cancel');
        } else if (cmd === 'toggle-popover') {
          if (typeof target.togglePopover === 'function') {
            target.togglePopover();
          } else {
            target.classList.toggle(':popover-open');
          }
        } else if (cmd === 'hide-popover') {
          if (typeof target.hidePopover === 'function') {
            target.hidePopover();
          } else {
            target.classList.remove(':popover-open');
          }
          // Return focus to trigger control when hidden from inside popover
          const trigger = document.querySelector(`button[commandfor="${targetId}"][command="toggle-popover"]`);
          if (trigger instanceof HTMLElement) trigger.focus();
        }
      });
    }
  }

  // Ensure closing a popover from an internal button always returns focus to its invoker
  const controlsPopover = document.getElementById('controls-popover');
  const controlsTrigger = document.getElementById('btn-controls');
  if (controlsPopover && controlsTrigger) {
    controlsPopover.addEventListener('toggle', (event) => {
      if (event.newState === 'closed' && document.activeElement === document.body) {
        controlsTrigger.focus();
      }
    });
  }

  // 2. Popover fallback check (do NOT unconditionally load polyfills)
  if (!Object.hasOwn(HTMLElement.prototype, 'popover')) {
    for (const el of document.querySelectorAll('[popover]')) {
      el.setAttribute('role', 'region');
    }
  }

  // 3. `<dialog closedby="any">` light-dismiss fallback (press + release outside bounds)
  if (!('closedBy' in HTMLDialogElement.prototype)) {
    const isOutside = (e, dialog) => {
      const r = dialog.getBoundingClientRect();
      return e.clientX < r.left || e.clientX > r.right || e.clientY < r.top || e.clientY > r.bottom;
    };

    for (const dialog of document.querySelectorAll('dialog[closedby="any"]')) {
      let pressedOutside = false;
      dialog.addEventListener('pointerdown', (e) => {
        pressedOutside = isOutside(e, dialog);
      });
      dialog.addEventListener('pointerup', (e) => {
        if (pressedOutside && isOutside(e, dialog)) {
          closeDialogSmoothly(dialog, '');
        }
      });
    }
  }

  // Route Esc / native cancel through smooth close helper on browsers lacking native exit
  for (const dialog of document.querySelectorAll('dialog')) {
    dialog.addEventListener('cancel', (event) => {
      if (!supportsTopLayerExit()) {
        event.preventDefault();
        closeDialogSmoothly(dialog, '');
      }
    });
  }
}

/**
 * Observes stage visibility using `contentvisibilityautostatechange` (or IntersectionObserver
 * fallback) plus `document.visibilitychange` to conserve CPU/battery when hidden.
 * @param {HTMLElement} stageEl
 * @param {(visible: boolean) => void} onVisibilityChange
 */
export function observeStageVisibility(stageEl, onVisibilityChange) {
  let stageRendered = true;
  let tabVisible = !document.hidden;

  const emit = () => onVisibilityChange(stageRendered && tabVisible);

  document.addEventListener('visibilitychange', () => {
    tabVisible = !document.hidden;
    emit();
  });

  if ('contentVisibility' in document.documentElement.style) {
    stageEl.addEventListener('contentvisibilityautostatechange', (event) => {
      stageRendered = !event.skipped;
      emit();
    });
  }

  if ('IntersectionObserver' in window) {
    const observer = new IntersectionObserver(
      (entries) => {
        for (const entry of entries) {
          stageRendered = entry.isIntersecting;
          emit();
        }
      },
      {rootMargin: '120px'},
    );
    observer.observe(stageEl);
  }
}

/**
 * Manages keyboard, touch pointer buttons, and Gamepad API inputs.
 */
export class InputController {
  /**
   * @param {{onPauseToggle: () => void, onQuickRestart: () => void}} actions
   */
  constructor(actions) {
    this.actions = actions;
    this.keys = {
      left: false,
      right: false,
      accelerate: false,
      brake: false,
      nitro: false,
    };
    this.touch = {
      left: false,
      right: false,
      accelerate: false,
      brake: false,
      nitro: false,
    };

    this.bindKeyboard();
    this.bindTouchButtons();
  }

  bindKeyboard() {
    const mapCode = (code) => {
      switch (code) {
        case 'ArrowLeft':
        case 'KeyA':
          return 'left';
        case 'ArrowRight':
        case 'KeyD':
          return 'right';
        case 'ArrowUp':
        case 'KeyW':
          return 'accelerate';
        case 'ArrowDown':
        case 'KeyS':
          return 'brake';
        case 'Space':
        case 'ShiftLeft':
        case 'ShiftRight':
          return 'nitro';
        default:
          return null;
      }
    };

    window.addEventListener('keydown', (e) => {
      // Ignore shortcuts while a modal dialog or form input is active
      if (document.querySelector('dialog[open]')) return;
      if (e.target instanceof HTMLElement && ['INPUT', 'SELECT', 'TEXTAREA'].includes(e.target.tagName)) {
        return;
      }

      if (e.code === 'KeyP' || e.code === 'Escape') {
        this.actions.onPauseToggle();
        return;
      }
      if (e.code === 'KeyR') {
        this.actions.onQuickRestart();
        return;
      }

      const action = mapCode(e.code);
      if (action) {
        e.preventDefault();
        this.keys[action] = true;
      }
    });

    window.addEventListener('keyup', (e) => {
      const action = mapCode(e.code);
      if (action) {
        this.keys[action] = false;
      }
    });

    window.addEventListener('blur', () => {
      for (const k of Object.keys(this.keys)) {
        this.keys[k] = false;
      }
    });
  }

  bindTouchButtons() {
    for (const btn of document.querySelectorAll('.touch-btn[data-control]')) {
      const control = btn.getAttribute('data-control');
      if (!control) continue;

      const setActive = (active) => {
        this.touch[control] = active;
        btn.setAttribute('data-active', String(active));
      };

      btn.addEventListener('pointerdown', (e) => {
        e.preventDefault();
        btn.setPointerCapture?.(e.pointerId);
        setActive(true);
      });
      btn.addEventListener('pointerup', () => setActive(false));
      btn.addEventListener('pointercancel', () => setActive(false));
    }
  }

  /**
   * Polls combined keyboard, touch, and connected Gamepad state.
   */
  readState() {
    let gpLeft = false;
    let gpRight = false;
    let gpGas = false;
    let gpBrake = false;
    let gpNitro = false;

    const pads = navigator.getGamepads ? navigator.getGamepads() : [];
    const pad = pads && pads[0];
    if (pad) {
      const axisX = pad.axes[0] || 0;
      gpLeft = axisX < -0.25 || Boolean(pad.buttons[14]?.pressed);
      gpRight = axisX > 0.25 || Boolean(pad.buttons[15]?.pressed);
      gpGas = Boolean(pad.buttons[0]?.pressed || pad.buttons[7]?.pressed);
      gpBrake = Boolean(pad.buttons[1]?.pressed || pad.buttons[6]?.pressed);
      gpNitro = Boolean(pad.buttons[2]?.pressed || pad.buttons[5]?.pressed);
    }

    return {
      left: this.keys.left || this.touch.left || gpLeft,
      right: this.keys.right || this.touch.right || gpRight,
      accelerate: this.keys.accelerate || this.touch.accelerate || gpGas,
      brake: this.keys.brake || this.touch.brake || gpBrake,
      nitro: this.keys.nitro || this.touch.nitro || gpNitro,
    };
  }
}
