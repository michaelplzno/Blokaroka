const byId = id => document.getElementById(id);
const prefix = 'blokaroka.ticket.';
const svg = 'http://www.w3.org/2000/svg';

// Keep file contents local until the player sees the exact build and
// chooses to submit. Never interpolate a file's strings into SVG markup.
function validate(build) {
  const bad = new Error('Choose a train car JSON export or a private .blokticket file.');
  if (build?.version !== 1 || Object.keys(build).length !== 2 ||
      !Array.isArray(build.pieces) || !build.pieces.length || build.pieces.length > 192) throw bad;
  const occupied = new Map();
  const groups = [];
  let previous = -1;
  for (const row of build.pieces) {
    if (!Array.isArray(row) || row.length !== 5 || !row.every(Number.isInteger)) throw bad;
    const [x, y, width, color, mask] = row;
    if (x < 0 || y < 0 || y >= 12 || ![1, 2, 4].includes(width) || x + width > 16 ||
        mask < 0 || mask >= (1 << width) || color < 0 || color > 16 || x + 16*y <= previous) throw bad;
    previous = x + 16*y;
    const links = new Set();
    groups.push(links);
    for (let i = 0; i < width; i++) {
      const cell = previous + i;
      if (occupied.has(cell)) throw bad;
      occupied.set(cell, links);
      if (mask & (1 << i)) {
        const upper = occupied.get(cell - 16);
        if (!upper) throw bad;
        links.add(upper);
        upper.add(links);
      }
    }
  }
  const connected = new Set([groups[0]]);
  for (const links of connected) for (const other of links) connected.add(other);
  if (connected.size !== groups.length || build.pieces[0][1] !== 0 ||
      !build.pieces.some(row => row[0] === 0)) throw bad;
  return build;
}

function ticketFrom(data) {
  if (typeof data?.ticket !== 'string' || !/^[0-9a-f]{64}$/.test(data.ticket))
    throw new Error('Invalid ticket.');
  // Older tickets predate the public train. Never send a preview ticket
  // to production or retry a public build in the staging queue.
  if (data.train ? data.train !== location.hostname : location.hostname === 'blokaroka.com')
    throw new Error('This ticket belongs to another train. Check the site where you shipped it.');
  return { train: location.hostname, ticket: data.ticket, cargo: validate(data.cargo) };
}

async function post(path, ticket, cargo) {
  const headers = { 'X-Blokaroka': '1' };
  if (ticket) headers['X-Train-Ticket'] = ticket;
  if (cargo) headers['Content-Type'] = 'application/json';
  const response = await fetch('/api/' + path, {
    method: 'POST', headers, body: cargo ? JSON.stringify(cargo) : undefined,
    cache: 'no-store', credentials: 'omit', redirect: 'error', signal: AbortSignal.timeout(12000)
  });
  if (response.status === 429) throw new Error('Too many requests. Try again in ten minutes.');
  if (response.status === 409) throw new Error('This ticket belongs to another build.');
  if (response.status === 404) throw new Error('No matching ticket or car on this train.');
  if (!response.ok) throw new Error('Could not complete that request. Check the ticket before retrying.');
  return ticket ? response.json() : null;
}

export function setupShipping(draw, refresh) {
  const report = byId('report').querySelector('form');
  report.onsubmit = async event => {
    event.preventDefault();
    const number = byId('carNumber').valueAsNumber;
    const reason = byId('reason').value;
    if (!Number.isSafeInteger(number) || number < 1) return;
    const submit = report.querySelector('button');
    submit.disabled = true;
    try {
      await post('train/' + number + '/report?reason=' + encodeURIComponent(reason));
      byId('reportResult').textContent = 'Car #' + number + ' sent to the review team.';
    } catch (error) {
      byId('reportResult').textContent = error.message;
    } finally {
      submit.disabled = false;
    }
  };

  const file = byId('file'), platform = byId('platform'), preview = byId('preview');
  const send = byId('send'), cancel = byId('cancel'), notice = byId('notice');
  let ready;
  function stage(cargo) {
    ready = cargo;
    preview.innerHTML = draw(cargo);
    preview.setAttribute('aria-label', cargo ? 'Your creation on a flatcar' : 'Empty flatcar');
    byId('dropHint').hidden = !!cargo;
    send.hidden = cancel.hidden = !cargo;
    byId('choose').hidden = !!cargo;
    notice.textContent = cargo ? 'If approved, everyone can see and grab a copy.' : '';
  }

  const cards = new Map();
  function showTicket(item) {
    const { ticket, cargo } = item;
    if (cards.has(ticket)) return cards.get(ticket);
    const card = document.createElement('article');
    const picture = document.createElementNS(svg, 'svg');
    picture.setAttribute('viewBox', '-160 0 320 230');
    picture.innerHTML = draw(cargo);
    const actions = document.createElement('div');
    const message = document.createElement('p');
    message.setAttribute('role', 'status');
    message.textContent = 'Check your delivery';
    const link = document.createElement('a');
    link.hidden = true;
    actions.append(message, link);
    card.append(picture, actions);
    byId('ticketList').prepend(card);
    function button(text, click) {
      const element = document.createElement('button');
      element.textContent = text;
      element.onclick = click;
      actions.append(element);
      return element;
    }
    function update(result) {
      const labels = { pending: 'Waiting for review', approved: 'Approved', withdrawn: 'Withdrawn',
        declined: 'Declined', removed: 'Removed', expired: 'Review expired' };
      message.textContent = labels[result.state] || 'Check again';
      retry.hidden = true;
      withdraw.hidden = !['pending','approved'].includes(result.state);
      link.hidden = result.state !== 'approved';
      if (!link.hidden) {
        link.href = '/train/' + result.number;
        link.textContent = 'Visit car #' + result.number;
      }
    }
    async function request(action) {
      const buttons = actions.querySelectorAll('button');
      buttons.forEach(b => b.disabled = true);
      message.textContent = 'Checking the train…';
      try {
        const result = await post(action ? 'shipments/' + action : 'shipments', ticket, action ? null : cargo);
        update(result);
        if (action === 'withdraw') refresh();
      } catch (error) {
        message.textContent = error.message;
        retry.hidden = action === 'withdraw';
      } finally {
        buttons.forEach(b => b.disabled = false);
      }
    }
    button('Check status', () => request('status'));
    const retry = button('Retry submission', () => {
      if (confirm('Send this build for public review using the same ticket?')) request('');
    });
    const withdraw = button('Withdraw', () => {
      if (confirm('Withdraw this build? Copies already grabbed by players will remain.')) request('withdraw');
    });
    retry.hidden = withdraw.hidden = true;
    button('Save private ticket', () => {
      const url = URL.createObjectURL(new Blob([JSON.stringify(item)], { type: 'application/json' }));
      const a = document.createElement('a');
      a.href = url;
      a.download = 'train-' + Date.now() + '.blokticket';
      a.click();
      setTimeout(() => URL.revokeObjectURL(url), 1000);
    });
    cards.set(ticket, request);
    return request;
  }

  function save(item) {
    // Persist before sending. A lost response must never force the player
    // to submit a second copy or lose control of their creation.
    localStorage.setItem(prefix + item.ticket, JSON.stringify(item));
    return showTicket(item);
  }
  try {
    for (const key of Object.keys(localStorage).filter(key => key.startsWith(prefix))) {
      try { showTicket(ticketFrom(JSON.parse(localStorage.getItem(key)))); }
      catch { /* Leave any unreadable local data untouched. */ }
    }
  } catch { byId('ticketList').textContent = 'Enable site storage to keep shipment tickets.'; }

  async function choose(input) {
    stage(null);
    if (!input) return;
    try {
      if (input.size > 9216) throw new Error('This file is too large for a train car.');
      const data = JSON.parse(await input.text());
      if (data?.ticket) {
        const check = save(ticketFrom(data));
        byId('tickets').scrollIntoView();
        await check('status');
      } else stage(validate(data));
    } catch (error) {
      notice.textContent = error instanceof SyntaxError ? 'Choose a valid JSON export.' : error.message;
    }
  }
  byId('choose').onclick = () => file.click();
  file.onchange = () => { choose(file.files[0]); file.value = ''; };
  platform.ondragover = e => { e.preventDefault(); platform.classList.add('over'); };
  platform.ondragleave = () => platform.classList.remove('over');
  platform.ondrop = e => {
    e.preventDefault();
    platform.classList.remove('over');
    choose(e.dataTransfer.files[0]);
  };
  cancel.onclick = () => stage(null);
  send.onclick = () => {
    if (!ready) return;
    const bytes = crypto.getRandomValues(new Uint8Array(32));
    const ticket = Array.from(bytes, b => b.toString(16).padStart(2, '0')).join('');
    try {
      const request = save({ train: location.hostname, ticket, cargo: ready });
      stage(null);
      byId('tickets').scrollIntoView();
      request('');
    } catch {
      notice.textContent = 'Could not save your ticket. Enable site storage before sending.';
    }
  };
  stage(null);
}
