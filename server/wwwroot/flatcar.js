// The API keeps colors as stable IDs. Match the desktop palette exactly.
const palette = [
  '#f2f3f2', '#c4281b', '#f5cd2f', '#4b974a', '#0d69ab',
  '#fee9f3', '#eea6c9', '#d67297', '#aa5a7f',
  '#bee5e3', '#76ced7', '#3cbada', '#2d85bd',
  '#c7fb9b', '#91d955', '#66b231', '#41831c'
];
// All SVG geometry comes from numbers. The car data supplies no markup.
export function rect(x, y, width, height, color) {
  return `<rect x="${x}" y="${y}" width="${width}" height="${height}" fill="${color}"/>`;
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

export function flatcar(car, offset = 0) {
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
