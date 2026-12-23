import { flatcar, rect } from './flatcar.js';
import { setupShipping } from './shipping.js';
const byId = id => document.getElementById(id);
if (['localhost', '127.0.0.1', '[::1]'].includes(location.hostname)) {
  byId('edition').textContent = 'Local preview';
  byId('shipping').textContent = 'Drag a build onto the striped flatcar and let go when the lamps turn green. The build leaves your desktop. Choose Newest car to see the delivery on this PC.';
}
const rail = byId('rail');
const older = byId('older');
const newer = byId('newer');
const share = byId('share');
const status = byId('status');
let selected;
let request;

function landscape() {
  let art = '<circle cx="314" cy="60" r="39" fill="#ffedaa"/>';
  for (const [x, y] of [[-401, 37], [-133, 69], [122, 28], [408, 85]]) {
    art += rect(x, y, 80, 10, '#fff9e8') + rect(x + 22, y - 10, 35, 10, '#fff9e8');
  }
  // Three layers of stepped hills behind the rails.
  for (const [i, color] of ['#95caba', '#70b6a4', '#448a80'].entries()) {
    for (let x = -500; x < 500; x += 20) {
      const height = 105 - i * 29 + Math.round(3 * Math.sin(x / 65 + i * 2)) * 10;
      art += rect(x, 250 - height, 21, height, color);
    }
  }
  art += rect(-500, 226, 1000, 24, '#24334a');
  for (let x = -500; x < 500; x += 32)
    art += rect(x, 230, 20, 10, '#af7654');
  return art + rect(-500, 226, 1000, 4, '#b9cbd3');
}

const scenery = landscape();
function sizeScene() {
  // Keep the selected car legible on narrow screens.
  const width = Math.max(330, Math.min(960, rail.clientWidth * 1.14));
  rail.setAttribute('viewBox', `${-width / 2} 0 ${width} 250`);
}
new ResizeObserver(sizeScene).observe(rail);

function show(cars, number) {
  const index = cars.findIndex(car => car.number === number);
  selected = number;
  if (!byId('report').open) byId('carNumber').value = number || '';
  rail.innerHTML = scenery + cars.map((car, i) => flatcar(car, i - index)).join('');
  rail.setAttribute('aria-label', cars.length ? 'Train showing ' + cars.map(c => '#' + c.number).join(', ') : 'Empty track');
  status.textContent = number ? 'Car #' + number : 'No cars yet';
  older.disabled = index < 1;
  newer.disabled = index < 0 || index === cars.length - 1;
  share.disabled = !number;
  share.textContent = 'Copy link';
  older.onclick = () => visit(cars[index - 1].number);
  newer.onclick = () => visit(cars[index + 1].number);
}

async function load(number, newest = false) {
  // Fast clicks and back/forward navigation can overlap requests.
  // A slow response for the previous car should never replace this one.
  request?.abort();
  request = new AbortController();
  const { signal } = request;
  const options = { signal, cache: 'no-store' };
  const query = number != null ? '?limit=3&around=' + number : '?limit=3';
  show([], null);
  status.textContent = 'Loading train…';
  try {
    const response = await fetch('/api/train' + query, options);
    if (signal.aborted) return;
    if (response.status === 404 || response.status === 400) {
      status.textContent = 'Car unavailable';
    } else {
      if (!response.ok) throw new Error();
      const cars = await response.json();
      // The first visit shows a full section. “Newest” deliberately
      // selects the last car, even when that leaves open track ahead.
      if (signal.aborted) return;
      const focus = newest ? cars.at(-1) : cars[Math.floor(cars.length / 2)];
      show(cars, number ?? focus?.number);
      if (newest && selected)
        history.pushState(null, '', '/train/' + selected);
    }
  } catch {
    if (!signal.aborted) status.textContent = 'Train offline';
  }
  if (signal.aborted) return;
  const counts = ['cars', 'bloks', 'recent'].map(byId);
  try {
    const response = await fetch('/api/stats', options);
    if (!response.ok) throw new Error();
    const stats = await response.json();
    const values = [stats.cars, stats.bloks ?? stats.studs, stats.carsLast24Hours];
    if (!signal.aborted) counts.forEach((node, i) => node.textContent = values[i].toLocaleString());
  } catch {
    if (!signal.aborted) counts.forEach(node => node.textContent = '—');
  }
}

function visit(number) {
  history.pushState(null, '', '/train/' + number);
  load(number);
}
function openLocation() {
  const match = location.pathname.match(/^\/train\/(\d+)\/?$/);
  load(match ? Number(match[1]) : undefined);
}
byId('latest').onclick = () => load(undefined, true);
share.onclick = async () => {
  const url = location.origin + '/train/' + selected;
  try {
    await navigator.clipboard.writeText(url);
    share.textContent = 'Copied!';
  } catch {
    window.prompt('Copy this car link', url);
  }
};
window.addEventListener('popstate', openLocation);

// The preview is independent of the live train. Replay the short, single-pass
// GIF on demand and keep the page silent until the visitor rings the bell.
const ring = byId('ring');
const bell = byId('bell');
const signal = ring.querySelector('img');
ring.disabled = false;
ring.onclick = async () => {
  byId('bellStatus').textContent = '';
  if (!matchMedia('(prefers-reduced-motion: reduce)').matches)
    signal.src = signal.src;
  try {
    bell.currentTime = 0;
    await bell.play();
  } catch (error) {
    if (error.name !== 'AbortError')
      byId('bellStatus').textContent = 'Sound unavailable on this device.';
  }
};

setupShipping(build => flatcar({ cargo: build }, 0), () => load(selected));
openLocation();
