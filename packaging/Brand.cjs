// Build the browser icons and social artwork from the Blokaroka emblem.
// Run with Node and sharp installed. The web service needs neither tool.
const sharp = require('sharp');
const fs = require('node:fs');
const path = require('node:path');
const { gzipSync } = require('node:zlib');
const output = path.resolve(__dirname, '../server/wwwroot/brand');
const icon = fs.readFileSync(path.join(output, 'icon.svg'));
const palette = ['#f2f3f2', '#c4281b', '#f5cd2f', '#4b974a', '#0d69ab'];

async function build() {
  const icons = [];
  for (const size of [16, 32, 48, 180, 192, 512]) {
    const png = await sharp(icon, { density: 512 }).resize(size).png().toBuffer();
    fs.writeFileSync(path.join(output, 'icon-' + size + '.png'), png);
    if (size < 64) icons.push({ size, png });
  }
  // Each directory entry points at a complete PNG in the ICO file.
  const directory = Buffer.alloc(6 + 16 * icons.length);
  directory.writeUInt16LE(1, 2);
  directory.writeUInt16LE(icons.length, 4);
  let pos = directory.length;
  icons.forEach(({ size, png }, index) => {
    const offset = 6 + index * 16;
    directory[offset] = directory[offset + 1] = size;
    directory.writeUInt16LE(1, offset + 4);
    directory.writeUInt16LE(32, offset + 6);
    directory.writeUInt32LE(png.length, offset + 8);
    directory.writeUInt32LE(pos, offset + 12);
    pos += png.length;
  });
  fs.writeFileSync(path.join(output, '../favicon.ico'),
    Buffer.concat([directory, ...icons.map(entry => entry.png)]));

  const landscape = [0,1,2].map((layer) => Array.from({length: 31}, (_,i) => {
    const y = 384 + layer * 46 + Math.round(3 * Math.sin(i/3 + layer*2)) * 15;
    return '<rect x="' + i*40 + '" y="' + y + '" width="41" height="300" fill="' +
      ['#b2debc','#78c4ac','#42a38e'][layer] + '"/>';
  }).join('')).join('');
  const wheels = [744,819,1011,1086].map(x => '<g transform="translate('+x+' 526)">' +
    '<circle r="29" fill="#13243a"/><circle r="17" fill="#98bbd3"/><circle r="9" fill="#294464"/></g>').join('');
  const track = Array.from({length: 26}, (_, i) =>
    '<rect x="' + i*48 + '" y="570" width="31" height="13" fill="#bd8556"/>').join('');
  const art = `<svg width="1200" height="630" xmlns="http://www.w3.org/2000/svg">
    <defs><linearGradient x2="0%" y2="100%" id="sky"><stop stop-color="#94dcf8"/><stop offset="80%" stop-color="#ffedc6"/></linearGradient></defs>
    <rect width="1200" height="630" fill="url(#sky)"/>
    <circle cx="1040" cy="130" r="73" fill="#fff4c4"/>
    <path d="M0 151h82v-24h86v24h52v23H0zM523 100h44V77h89v23h54v24H523zM1084 232h35v-20h54v20h34v22h-123z" fill="#fff" opacity=".82"/>
    ${landscape}
    <g fill="#192b44" font-family="Segoe UI, sans-serif" font-weight="bold">
      <image x="68" y="72" width="74" height="74" href="data:image/svg+xml;base64,${icon.toString('base64')}"/>
      <text x="161" y="121" font-size="27" letter-spacing="4">TASKBAR EXPRESS</text>
      <text x="60" y="283" font-size="108" letter-spacing="-6" font-family="Arial Black, sans-serif">Blokaroka</text>
      <text x="69" y="342" font-size="34">Build on your Windows desktop.</text>
      <text x="69" y="385" font-size="34">Share a ride with everyone.</text>
      <rect x="68" y="440" rx="16" width="409" height="72" fill="#192b44"/>
      <text x="272" y="486" font-size="26" text-anchor="middle" letter-spacing="2" fill="#ffda64">FREE &amp; OPEN SOURCE</text>
    </g>
    <path d="M0 555H1200V630H0z" fill="#192b44"/><path d="M0 555H1200V564H0z" fill="#adc5d3"/>${track}
    ${wheels}<path fill="#192b44" d="M646 458h538v45H646z"/>
    <path fill="#ffc850" d="M646 458h538v12H646z"/><path fill="#e15237" d="M655 470h520v14H655z"/>
    <rect x="883" y="480" width="64" height="30" rx="6" fill="#ffc850"/>
  </svg>`;
  // The server overlays approved pieces on this empty wagon in memory.
  const base = await sharp(Buffer.from(art)).removeAlpha().raw().toBuffer();
  fs.writeFileSync(path.join(__dirname, '../server/ShareCard.rgb.gz'), gzipSync(base));
  const { pieces } = require('../tests/cars/duck.json');
  const duck = pieces.map(([x,y,w,c]) => `<g transform="translate(${705+x*60} ${98+y*60})">
    <rect x="10" y="-12" width="${w*60-20}" height="15" fill="${palette[c]}"/>
    <rect width="${w*60-1}" height="59" fill="${palette[c]}"/>
    <rect width="${w*60-1}" height="8" fill="white" opacity=".26"/>
    <rect y="48" width="${w*60-1}" height="11" fill="#192b44" opacity=".17"/></g>`).join('');
  await sharp(base,{raw:{width:1200,height:630,channels:3}})
    .composite([{input:Buffer.from('<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="630">'+duck+'</svg>')}])
    .png().toFile(path.join(output,'share.png'));
}
build().catch(error => { console.error(error); process.exitCode = 1; });
