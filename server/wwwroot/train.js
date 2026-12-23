import { setupShipping } from './shipping.js';
// The API keeps colors as stable IDs. Match the desktop palette exactly.
const palette = [
  '#f2f3f2', '#c4281b', '#f5cd2f', '#4b974a', '#0d69ab',
  '#fee9f3', '#eea6c9', '#d67297', '#aa5a7f',
  '#bee5e3', '#76ced7', '#3cbada', '#2d85bd',
  '#c7fb9b', '#91d955', '#66b231', '#41831c'
];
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

// All SVG geometry comes from numbers. The car data supplies no markup.
function rect(x, y, width, height, color) {
  return `<rect x="${x}" y="${y}" width="${width}" height="${height}" fill="${color}"/>`;
}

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

// Each row tuple describes one real piece. In particular, two pieces
// that touch stay separate even if both happen to be the same yellow.
function cargo(pieces) {
  const width = Math.max(...pieces.map(([x, , size]) => x + size));
  const height = Math.max(...pieces.map(([, y]) => y + 1));
  const unit = Math.min(22, 245 / width, 162 / height);
  const occupied = new Set();
  let art = '';
  for (const [x, y, size, color] of pieces) {
    const left = (x - width / 2) * unit;
    const top = 185 - (height - y) * unit;
    const fill = palette[color];
    // Rows arrive in reading order. Hide connectors covered by the row above.
    for (let dx = 0; dx < size; dx++) {
      const cell = 16 * y + x + dx;
      if (!occupied.has(cell - 16))
        art += rect(left + (dx + .2) * unit, top - unit * .24, unit * .6, unit * .3, fill);
      occupied.add(cell);
    }
    art += rect(left, top, size * unit, unit, fill);
    art += rect(left, top, size * unit, unit * .14, '#ffffff55');
    art += rect(left, top + unit * .82, size * unit, unit * .18, '#14284233');
    art += rect(left, top, 1, unit, '#14284266');
  }
  return art;
}

function flatcar(car, offset) {
  const accent = offset === 0 ? '#ffd55e' : '#ec6244';
  let art = rect(-150, 196, 300, 7, '#26334a');
  for (const x of [-99, 99]) {
    art += `<circle cx="${x}" cy="211" r="15" fill="#172237"/>
            <circle cx="${x}" cy="211" r="8" fill="#9dbac8"/>
            <circle cx="${x}" cy="211" r="4" fill="#344661"/>`;
  }
  art += rect(-139, 185, 278, 21, '#25344c') + rect(-139, 185, 278, 6, accent);
  art += rect(-39, 191, 78, 23, accent);
  if (car.number) art += `<text y="208" text-anchor="middle" font-family="monospace" font-size="16"
    font-weight="bold" fill="#18263b">#${car.number}</text>`;
  if (car.cargo) art += cargo(car.cargo.pieces);
  return `<g transform="translate(${offset * 300} 0)">${art}</g>`;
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
setupShipping(build => flatcar({ cargo: build }, 0), () => load(selected));
openLocation();
