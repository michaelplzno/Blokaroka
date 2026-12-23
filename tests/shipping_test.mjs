// Run with node --test tests/shipping_test.mjs. Exercise the actual hub
// handlers offline, including the gap between a POST and its lost response.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { setupShipping } from '../server/wwwroot/shipping.js';

class Element {
  constructor(tag) { this.tag = tag; }
  children = [];
  append(...nodes) { this.children.push(...nodes); }
  prepend(node) { this.children.unshift(node); }
  setAttribute(key, value) { this[key] = value; }
  scrollIntoView() {}
  querySelector(tag) { return this.querySelectorAll(tag)[0]; }
  querySelectorAll(tag) { return this.children.filter(node => node.tag === tag); }
}

function platform() {
  globalThis.location = { hostname: 'blokaroka.com' };
  const nodes = {};
  globalThis.document = {
    createElement: tag => new Element(tag),
    createElementNS: (_, tag) => new Element(tag),
    getElementById: id => nodes[id] ??= new Element(id)
  };
  document.getElementById('report').append(new Element('form'));
  setupShipping(build => JSON.stringify(build), () => {});
  return nodes;
}

const fixture = name => readFile(new URL('./cars/' + name + '.json', import.meta.url), 'utf8');
const settle = () => new Promise(resolve => setImmediate(resolve));
async function choose(ui, text) {
  ui.file.files = [new File([text], 'build.json')];
  ui.file.onchange();
  await settle();
}

test('preview, cancel, lost reply, retry, ticket import and withdrawal', async () => {
  // Only the test's in-memory storage is available. No player data is used.
  const storage = { setItem(key, value) { this[key] = value; }, getItem(key) { return this[key]; } };
  Object.defineProperty(globalThis, 'localStorage', { value: storage, configurable: true });
  const calls = [];
  globalThis.fetch = async (path, options) => {
    const ticket = options.headers['X-Train-Ticket'];
    const saved = storage['blokaroka.ticket.' + ticket];
    calls.push({ path, ticket, saved, body: options.body });
    if (calls.length === 1) throw new Error('Lost response');
    if (path.endsWith('/withdraw')) return Response.json({ state: 'withdrawn' });
    if (path.endsWith('/status')) return Response.json({ state: 'approved', number: 7 });
    return Response.json({ state: 'pending', receipt: ticket });
  };
  globalThis.confirm = () => true;

  const ui = platform();
  for (const name of ['invalid/overlap', 'invalid/disconnected', 'invalid/version']) {
    await choose(ui, await fixture(name));
    assert.ok(ui.send.hidden && ui.notice.textContent);
  }
  const duck = await fixture('duck');
  await choose(ui, duck);
  assert.deepEqual(JSON.parse(ui.preview.innerHTML), JSON.parse(duck));
  ui.cancel.onclick();
  assert.ok(ui.send.hidden);
  await choose(ui, duck);
  assert.equal(calls.length, 0);
  ui.send.onclick();
  ui.send.onclick();
  await settle();
  assert.equal(calls.length, 1);
  const first = calls[0];
  assert.match(first.ticket, /^[0-9a-f]{64}$/);
  assert.deepEqual(JSON.parse(first.saved), { train: 'blokaroka.com', ticket: first.ticket, cargo: JSON.parse(duck) });
  assert.equal(first.path, '/api/shipments');
  assert.deepEqual(JSON.parse(first.body), JSON.parse(duck));

  const actions = page => page.ticketList.children[0].querySelector('div');
  const button = (page, text) => actions(page).children.find(node => node.textContent === text);
  const retry = button(ui, 'Retry submission');
  assert.equal(retry.hidden, false);
  retry.onclick();
  await settle();
  assert.deepEqual(calls[1], first);
  assert.equal(actions(ui).querySelector('p').textContent, 'Waiting for review');

  const reopened = platform();
  assert.equal(reopened.ticketList.children.length, 1);
  assert.equal(calls.length, 2);
  await choose(reopened, first.saved.replace('blokaroka.com', 'staging.blokaroka.com'));
  assert.equal(calls.length, 2);
  await choose(reopened, first.saved);
  assert.equal(calls[2].path, '/api/shipments/status');
  assert.equal(calls[2].body, undefined);
  assert.equal(actions(reopened).querySelector('a').href, '/train/7');
  button(reopened, 'Withdraw').onclick();
  await settle();
  assert.equal(calls[3].path, '/api/shipments/withdraw');
  assert.equal(calls[3].ticket, first.ticket);
  assert.ok(actions(reopened).querySelector('a').hidden);
  assert.equal(actions(reopened).querySelector('p').textContent, 'Withdrawn');
});
