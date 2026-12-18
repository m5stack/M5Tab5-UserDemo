const main = document.querySelector("main");
const devices = document.querySelector(".devices");
const titles = document.querySelectorAll("h1 a");
const reduced = matchMedia("(prefers-reduced-motion: reduce)");
const buttons = [...document.querySelectorAll("nav button")];

const themeButton = document.querySelector("#theme");
const systemDark = matchMedia("(prefers-color-scheme: dark)");
const themeKey = "tab5.theme";
let preference;
try {
  preference = localStorage.getItem(themeKey);
} catch { /* Storage can be unavailable in embedded previews. */ }

function applyTheme() {
  const dark = preference ? preference === "dark" : systemDark.matches;
  const root = document.documentElement;
  root.dataset.theme = dark ? "dark" : "light";
  document.querySelector('meta[name="theme-color"]').content = getComputedStyle(root).getPropertyValue("--paper").trim();
  themeButton.title = dark ? "Switch to light mode" : "Switch to dark mode";
  themeButton.setAttribute("aria-label", themeButton.title);
}
applyTheme();
systemDark.addEventListener("change", applyTheme);
themeButton.addEventListener("click", () => {
  const dark = document.documentElement.dataset.theme !== "dark";
  // Selecting the system's current appearance resumes automatic switching.
  preference = dark === systemDark.matches ? null : dark ? "dark" : "light";
  try {
    if (preference) localStorage.setItem(themeKey, preference);
    else localStorage.removeItem(themeKey);
  } catch { /* The switch still works for this visit. */ }
  applyTheme();
});

function createBoard(button, index) {
  const id = button.dataset.board;
  const name = button.getAttribute("aria-label");
  const slot = document.querySelector("#tablet").content.firstElementChild.cloneNode(true);
  const lcd = slot.querySelector(".lcd");
  const canvas = lcd.querySelector("canvas");

  devices.append(slot);
  canvas.id = "lcd-" + id;
  canvas.setAttribute("aria-label", name + " touchscreen");
  const screen = bindScreen(lcd, canvas);
  const face = slot.querySelector(".device");
  face.dataset.board = id;
  const shade = slot.querySelector(".shadow");
  const board = { slot, face, shade, screen, button, motion: createMotion(), start };
  button.addEventListener("click", () => select(index));

  const asset = file => "./" + id + "/" + file + "?v=" + versions[id];
  async function start() {
    board.start = null;
    try {
      const { default: launch } = await import(asset("app.js"));
      const app = await launch({ canvas, locateFile: asset, bindPointer: screen.bindPointer, paint: screen.paint });
      board.frame = app._web_frame;
    } catch (error) {
      console.error(error);
      lcd.textContent = "Could not load " + name + ". Reload to retry.";
    }
  }
  return board;
}

// Critically damped motion. Changing the target preserves both position and speed.
class Spring {
  constructor(value) {
    this.value = this.target = value;
    this.speed = 0;
  }

  advance(seconds, rate) {
    const delta = this.value - this.target;
    const v = this.speed + delta * rate;
    const decay = Math.exp(-rate * seconds);
    this.speed = (this.speed - rate * v * seconds) * decay;
    this.value = this.target + (delta + v * seconds) * decay;
    if (reduced.matches || (Math.abs(this.value - this.target) < .0002 && Math.abs(this.speed) < .005)) {
      this.value = this.target;
      this.speed = 0;
    }
  }
}

// Interpolate through random control points without stopping at each one.
// Independent intervals keep the different axes from reversing together.
function wander(interval) {
  const sample = () => Math.random() * 2 - 1;
  let a = sample(), b = sample(), c = sample(), d = sample();
  let t = Math.random();
  return dt => {
    t += dt / interval;
    if (t >= 1) {
      t -= 1;
      [a, b, c, d] = [b, c, d, sample()];
    }
    const start = (c - a) / 2;
    const end = (d - b) / 2;
    return b + t * (start + t * (3 * (c - b) - 2 * start - end + t * (2 * (b - c) + start + end)));
  };
}

// Each board starts at its own random pose and resumes where it stopped.
function createMotion() {
  const sway = wander(2.6);
  const rise = wander(1.75);
  const pitch = wander(4);
  const yaw = wander(5);
  const roll = wander(3.6);
  return dt => ({ x: sway(dt), y: rise(dt), pitch: pitch(dt), yaw: yaw(dt), roll: roll(dt) });
}

const boards = buttons.map(createBoard);
const page = new Spring(0);
const drift = new Spring(1);
const clampPage = value => Math.max(0, Math.min(boards.length - 1, value));
let width, step, bounds;
let hover = false;
let pressed = false;
let drag;

function measure() {
  bounds = devices.getBoundingClientRect();
  width = bounds.width;
  // Share the extra space with the neighbouring board once the device stops growing.
  const margin = (innerWidth - width) / 2;
  const peek = Math.min(.3 * width, .4 * margin);
  step = width + margin - peek;
  for (const board of boards) board.offset = null;
}
measure();
window.addEventListener("resize", measure);

function select(target) {
  const next = clampPage(target);
  if (page.target !== next) boards[page.target].screen.cancel();
  page.target = next;
  boards.forEach(({ button }, i) => button.setAttribute("aria-pressed", i === next));
}

let lastHeadingPosition = 0;
function updateHeading(position) {
  if (position === lastHeadingPosition) return;
  const current = Math.round(position);
  const last = Math.round(lastHeadingPosition);
  lastHeadingPosition = position;
  if (current !== last) {
    titles[current].inert = false;
    titles[current].removeAttribute("aria-hidden");
    if (document.activeElement === titles[last]) titles[current].focus({ preventScroll: true });
    titles[last].inert = true;
    titles[last].setAttribute("aria-hidden", "true");
  }
  titles.forEach((link, index) => {
    const offset = index - position;
    const label = link.firstElementChild;
    label.style.transform = `translateX(${offset * 4.4}em)`;
    // Finish the fade in the middle half of the slide, before the spring settles.
    const fade = Math.max(0, Math.min(1, (.75 - Math.abs(offset)) * 2));
    label.style.opacity = fade * fade * (3 - 2 * fade);
  });
}

function position(board, offset, elapsed) {
  const distance = Math.abs(offset);
  if (distance >= 1 && board.offset === offset && board.reduced === reduced.matches) return;
  board.reduced = reduced.matches;
  const live = distance < .12 && !drag;
  const { slot, face, shade } = board;
  if (live !== board.live) {
    board.live = live;
    slot.classList.toggle("current", live);
    slot.setAttribute("aria-hidden", !live);
  }
  if (board.offset !== offset) {
    board.offset = offset;
    slot.style.transform = `translateX(${offset * step}px)`;
  }

  // Hover steadies only the centre. Blend back to the resting pose during a slide.
  const t = Math.min(1, distance);
  const amount = reduced.matches ? 0 : drift.value + (1 - drift.value) * t * t * (3 - 2 * t);
  if (!amount) {
    board.pitch = board.yaw = 0;
    if (face.style.transform) {
      face.style.transform = "";
      shade.style.transform = "";
      shade.style.opacity = "";
    }
    return;
  }
  const pose = board.motion(elapsed);
  const x = pose.x * amount;
  const y = pose.y * amount;
  const lift = (.5 + pose.pitch * .34 - pose.y * .16);
  // The LCD and accelerometer use the same angles, including the return to level.
  board.pitch = amount * 7.45 * pose.pitch * Math.PI / 180;
  board.yaw = amount * 3.35 * pose.yaw * Math.PI / 180;
  face.style.transform =
    `perspective(${width * 1.55}px) translate(${x * .94}%, ${y * 1.65}%)
     rotateZ(${amount * 1.65 * pose.roll}deg)
     rotateY(${board.yaw}rad)
     rotateX(${board.pitch}rad)`;
  shade.style.transform =
    `translate(${x * .76}%, ${3 + amount * (lift * 5 - 2) + y * .6}%) scale(.98, .975)`;
  shade.style.opacity = .54 + amount * (lift * .52 - .12);
}

let last = performance.now();
function tick(now) {
  const dt = Math.max(0, (now - last) / 1000);
  last = now;
  drift.target = hover || pressed || reduced.matches ? 0 : 1;
  drift.advance(dt, drift.target ? 11 : 27);
  if (!drag) page.advance(dt, 18);
  updateHeading(page.value);
  const elapsed = drift.value ? Math.min(dt, .1) : 0;
  for (const [index, board] of boards.entries()) {
    const selected = index === page.target;
    position(board, index - page.value, selected && !drag ? elapsed : 0);
    if (selected && board.live) {
      board.start?.();
      board.frame?.(board.pitch, board.yaw);
    }
  }
  requestAnimationFrame(tick);
}
requestAnimationFrame(tick);

window.addEventListener("keydown", event => {
  if (event.altKey || event.ctrlKey || event.metaKey || event.repeat || drag || pressed) return;
  if (event.key === "ArrowLeft" || event.key === "ArrowRight") {
    event.preventDefault();
    select(page.target + (event.key === "ArrowLeft" ? -1 : 1));
  }
});

// Use the unprojected footprint for hover so a moving corner can't repeatedly enter and leave.
main.addEventListener("pointermove", event => {
  if (!event.isPrimary) return;
  if (event.pointerType !== "touch") {
    hover = !!event.target.closest(".current .device") ||
            (event.clientX >= bounds.left && event.clientX <= bounds.right &&
             event.clientY >= bounds.top && event.clientY <= bounds.bottom);
  }
  if (event.pointerId !== drag?.id) return;
  const dx = event.clientX - drag.x;
  const raw = drag.start - dx / step;
  const limit = clampPage(raw);
  const next = limit + .06 * Math.tanh((raw - limit) * 4);
  const elapsed = Math.max(event.timeStamp - drag.time, 8);
  page.speed = Math.max(-4, Math.min(4, (next - page.value) * 1000 / elapsed));
  drag.time = event.timeStamp;
  page.value = next;
});
main.addEventListener("pointerleave", event => {
  if (event.pointerType !== "touch") hover = false;
});

main.addEventListener("pointerdown", event => {
  if (event.button !== 0 || !event.isPrimary || pressed || drag) return;
  if (event.pointerType === "touch") hover = !!event.target.closest(".current");
  if (event.target.closest(".current .lcd")) {
    pressed = true;
    return;
  }
  if (event.target.closest("button, a")) return;
  main.setPointerCapture(event.pointerId);
  const side = event.target.closest(".slot:not(.current)") ? Math.sign(event.clientX - innerWidth / 2) : 0;
  drag = { id: event.pointerId, x: event.clientX, time: event.timeStamp, start: page.value, side };
});

function release(event) {
  if (!event.isPrimary) return;
  pressed = false;
  if (event.pointerId !== drag?.id) return;
  if (event.timeStamp - drag.time > 60) page.speed = 0;
  if (event.type === "pointerup") {
    const dx = drag.x - event.clientX;
    if (Math.abs(dx) > Math.min(step * .12, 60)) {
      select(Math.round(drag.start) + Math.sign(dx));
    } else if (Math.abs(dx) < 6 && drag.side) {
      select(page.target + drag.side);
    }
  }
  drag = null;
}
for (const type of ["pointerup", "pointercancel", "lostpointercapture"]) main.addEventListener(type, release);
window.addEventListener("blur", () => {
  hover = pressed = false;
  drag = null;
});
