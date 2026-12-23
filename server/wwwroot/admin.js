import { flatcar } from './flatcar.js';

const byId = id => document.getElementById(id);
const production = location.hostname === 'blokaroka.com';
const destination = production ? 'public train' : 'staging train';
byId('environment').textContent = 'Taskbar Express / ' + destination;
byId('launcher').textContent = production ? 'ops/production/Review.cmd' : 'ops/staging/Review.cmd';
const cards = byId('cards');
const login = byId('login');
const desk = byId('desk');
const logout = byId('logout');
const notice = byId('notice');
let view = 'pending';
let skip = 0;
let previous = 0;
let lookupNumber;
let pageLength = 0;
let busy = false;

// A fixed sample duck keeps the sign-in page independent of private cargo.
byId('welcome').innerHTML = flatcar({ cargo: { pieces: [
  [4,0,2,2,0],[4,1,1,2,1],[5,1,1,4,1],[4,2,1,2,1],[5,2,2,1,1],
  [0,3,1,2,0],[4,3,2,2,3],[0,4,4,2,1],[4,4,2,2,3],[1,5,4,2,15]
] } });

function signedOut() {
  cards.replaceChildren();
  desk.hidden = logout.hidden = true;
  login.hidden = false;
  byId('code').value = '';
  byId('code').focus();
  notice.replaceChildren();
  view = 'pending';
  skip = 0;
}

function message(text, error = false) {
  notice.textContent = text;
  notice.classList.toggle('error', error);
}

async function request(path, method = 'GET', code) {
  const headers = { 'X-Blokaroka-Review': '1' };
  if (code) headers['X-Review-Code'] = code;
  const response = await fetch('/admin/api/' + path, {
    method, headers, credentials: 'same-origin', cache: 'no-store',
    redirect: 'error', signal: AbortSignal.timeout(12000)
  });
  if (response.status === 401) {
    const wasOpen = !desk.hidden;
    signedOut();
    if (code) throw new Error('Invalid or expired code. Open Review.cmd for a fresh code.');
    if (wasOpen) throw new Error('Your session ended. Please sign in again.');
    return null;
  }
  if (response.status === 429) throw new Error('Too many attempts. Try again in five minutes.');
  if (response.status === 409) throw new Error('This item has already changed. Refresh the queue.');
  if (!response.ok) throw new Error('Request failed. Refresh before trying again.');
  return response.status === 204 ? null : response.json();
}

// Keep a slow response from replacing a newer page, and prevent a double
// click from acting on the next creation after a decision.
async function run(task) {
  if (busy) return;
  busy = true;
  message('Checking the train…');
  const controls = document.querySelectorAll('button');
  controls.forEach(control => control.disabled = true);
  try {
    await task();
  } catch (error) {
    message(error.message, true);
    notice.scrollIntoView({ block: 'nearest' });
  } finally {
    controls.forEach(control => control.disabled = false);
    busy = false;
  }
}

function publicLink(number) {
  const link = document.createElement('a');
  link.href = '/train/' + number;
  link.textContent = 'View car #' + number + ' ↗';
  link.target = '_blank';
  link.rel = 'noopener';
  return link;
}

function decide(number, action, question) {
  if (question && !confirm(question)) return;
  run(async () => {
    const group = view === 'pending' ? 'submissions' : 'cars';
    const result = await request(group + '/' + number + '/' + action, 'POST');
    if (view === 'lookup') {
      view = 'pending';
      skip = 0;
    }
    await refresh();
    if (desk.hidden) return;
    const labels = {
      approve: 'Approved! ', decline: 'Submission #' + number + ' declined.',
      dismiss: 'Reports dismissed. Car #' + number + ' is still on the train.',
      remove: 'Car #' + number + ' removed from the train.'
    };
    message(labels[action]);
    if (result?.number) notice.append(publicLink(result.number));
    notice.scrollIntoView({ block: 'nearest' });
  });
}

function card(item) {
  const node = byId('card').content.firstElementChild.cloneNode(true);
  const pending = view === 'pending';
  const { number, cargo } = item;
  const title = (pending ? 'Submission #' : 'Car #') + number;
  const svg = node.querySelector('svg');
  svg.innerHTML = flatcar({ number: pending ? null : number, cargo });
  svg.setAttribute('aria-label', title + ' preview');
  node.querySelector('h2').textContent = title;
  const count = cargo.pieces.reduce((sum, row) => sum + row[2], 0);
  node.querySelector('.when').textContent = count + (count === 1 ? ' blok' : ' bloks') +
    ' · ' + new Date(item.received).toLocaleString();
  if (view === 'reports') node.querySelector('.reason').textContent = 'Reported for ' + item.reason;
  const controls = node.querySelector('.controls');
  function button(label, style, action, question) {
    const element = document.createElement('button');
    element.className = style;
    element.textContent = label;
    element.onclick = () => decide(number, action, question);
    controls.append(element);
  }
  if (pending) {
    button('Approve', 'yes', 'approve', 'Publish submission #' + number + ' on the ' + destination + '?');
    button('Decline', 'no', 'decline', 'Decline submission #' + number + '? The builder keeps their local ticket.');
  } else {
    if (view === 'reports') button('Dismiss reports', 'yes', 'dismiss');
    button('Remove car', 'no', 'remove', 'Remove car #' + number + ' and retire its public link?');
    controls.append(publicLink(number));
  }
  return node;
}

async function refresh() {
  const reports = view === 'reports';
  const lookup = view === 'lookup';
  cards.replaceChildren();
  byId('previous').hidden = byId('more').hidden = true;
  byId('pending').setAttribute('aria-pressed', view === 'pending');
  byId('reports').setAttribute('aria-pressed', reports);
  byId('guide').textContent = lookup ? 'Public car lookup' : reports
    ? 'Reported cars stay public until removed. Dismiss reports to keep a car on the train.'
    : 'Oldest first. Approve all-ages builds to publish them on the ' + destination + '.';
  const page = await request(lookup ? 'cars/' + lookupNumber : 'queue?reports=' + reports + '&skip=' + skip);
  if (!page) return;
  login.hidden = true;
  desk.hidden = logout.hidden = false;
  if (lookup) {
    if (!page.items.length) return message('Car unavailable.', true);
    cards.append(card(page.items[0]));
  } else {
    if (!page.items.length && skip) {
      skip = 0;
      return refresh();
    }
    pageLength = page.items.length;
    previous = page.previous;
    byId('previous').hidden = !skip;
    byId('more').hidden = !page.more;
    cards.append(...page.items.map(card));
    if (!pageLength) return message(reports ? 'No reports to review.' : 'All caught up. No pending builds.');
  }
  message('');
}

function select(name) {
  view = name;
  skip = 0;
  return refresh();
}
login.onsubmit = event => {
  event.preventDefault();
  run(async () => {
    const code = byId('code').value.trim();
    byId('code').value = '';
    await request('login', 'POST', code);
    await select('pending');
  });
};
logout.onclick = () => run(async () => {
  await request('logout', 'POST');
  signedOut();
  message('Signed out.');
});
byId('pending').onclick = () => run(() => select('pending'));
byId('reports').onclick = () => run(() => select('reports'));
byId('refresh').onclick = () => run(refresh);
byId('more').onclick = () => run(() => { skip += pageLength; return refresh(); });
byId('previous').onclick = () => run(() => { skip = previous; return refresh(); });
byId('lookup').onsubmit = event => {
  event.preventDefault();
  run(() => {
    lookupNumber = byId('number').valueAsNumber;
    return select('lookup');
  });
};

// Never restore a private queue from the browser's back-forward cache.
window.addEventListener('pagehide', signedOut);
window.addEventListener('pageshow', event => { if (event.persisted) location.reload(); });
run(refresh);
