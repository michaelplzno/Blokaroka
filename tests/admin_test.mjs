// Run the real admin module without storing credentials or touching staging.
import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';

class Element {
  children = [];
  fields = {};
  classList = { toggle() {} };
  hidden = true;
  focus() { this.focused = true; }
  setAttribute(name, value) { this[name] = value; }
  append(...nodes) { this.children.push(...nodes); }
  replaceChildren() { this.children = []; }
  querySelector(selector) { return this.fields[selector] ??= new Element(); }
  scrollIntoView() {}
}

test('reviewer follows the preview through approval, reports, lookup and sign-out', async () => {
  const ui = {};
  const ids = await readFile(new URL('../server/wwwroot/admin.html', import.meta.url), 'utf8');
  for (const match of ids.matchAll(/id="([^"]+)"/g)) ui[match[1]] = new Element();
  ui.card.content = { firstElementChild: { cloneNode: () => new Element() } };
  globalThis.window = { addEventListener() {} };
  globalThis.location = { hostname: 'blokaroka.com' };
  globalThis.document = {
    getElementById: id => ui[id],
    createElement: () => new Element(),
    querySelectorAll: () => []
  };

  const cargo = JSON.parse(await readFile(new URL('./cars/duck.json', import.meta.url), 'utf8'));
  const build = { number: 18, cargo, received: '2026-12-23T00:00:00Z' };
  const car = { ...build, number: 102, reason: 'spam' };
  let authenticated = false;
  let pending = [build];
  let reports = [car];
  const writes = [];
  globalThis.fetch = async (path, options) => {
    assert.equal(options.headers['X-Blokaroka-Review'], '1');
    if (options.method === 'POST') writes.push(path);
    if (path.endsWith('/login')) authenticated = options.headers['X-Review-Code'] === 'test-code';
    if (!authenticated) return new Response(null, { status: 401 });
    if (path.includes('/queue?')) return Response.json({ items: path.includes('reports=true') ? reports : pending });
    if (path.endsWith('/cars/102')) return Response.json({ items: [car] });
    if (path.endsWith('/submissions/18/approve')) {
      pending = [];
      return Response.json({ state: 'approved', number: 102 });
    }
    if (path.endsWith('/dismiss')) reports = [];
    if (path.endsWith('/logout')) authenticated = false;
    return new Response(null, { status: 204 });
  };

  const settle = () => new Promise(resolve => setImmediate(resolve));
  const event = { preventDefault() {} };
  const preview = () => ui.cards.children[0];
  const click = label => preview().querySelector('.controls').children.find(b => b.textContent === label).onclick();
  await import('../server/wwwroot/admin.js');
  await settle();
  assert.ok(ui.desk.hidden && !ui.login.hidden);
  assert.ok(ui.code.focused);
  ui.code.value = 'test-code';
  ui.login.onsubmit(event);
  await settle();
  assert.equal(ui.code.value, '');
  assert.ok(!ui.desk.hidden && ui.login.hidden);
  assert.match(preview().querySelector('svg').innerHTML, /#f5cd2f/);
  globalThis.confirm = () => false;
  click('Approve');
  assert.equal(writes.length, 1);
  globalThis.confirm = () => true;
  click('Approve');
  await settle();
  assert.equal(ui.notice.children.at(-1).href, '/train/102');
  ui.reports.onclick();
  await settle();
  assert.match(preview().querySelector('.reason').textContent, /spam/);
  click('Dismiss reports');
  await settle();
  ui.number.valueAsNumber = 102;
  ui.lookup.onsubmit(event);
  await settle();
  click('Remove car');
  await settle();
  ui.logout.onclick();
  await settle();
  assert.deepEqual(writes, ['login', 'submissions/18/approve', 'cars/102/dismiss', 'cars/102/remove', 'logout']
    .map(route => '/admin/api/' + route));
  assert.ok(ui.desk.hidden && !ui.login.hidden && !ui.cards.children.length);
});
