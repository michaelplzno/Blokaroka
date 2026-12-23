// Run with Node and Playwright. Every browser request is intercepted, so a
// test never creates a real visit, a Store click or a shipment.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const { chromium } = require('playwright');
const read = name => readFileSync(join(__dirname, '..', name), 'utf8');
const site = 'https://blokaroka.com';
const google = 'https://www.googletagmanager.com/gtag/js?id=G-WL5FFNYJP5';
const policy = file => read(file).match(/add_header Content-Security-Policy "([^"]+)"/)[1];
const tagOrigin = 'https://www.blokaroka.com';
const hubPolicy = policy('ops/staging/https.conf') + '; frame-src ' + tagOrigin + '/google-tag.html';
const framePolicy = policy('ops/production/Build-Server.ps1');
const html = read('server/wwwroot/index.html')
  .replace('{{analytics}}', '<script defer src="/analytics.js"></script>')
  .replaceAll('{{storeUrl}}', 'https://apps.microsoft.com/detail/9n1chd6cdjdc?cid=github');

test('public visits and Store clicks are isolated from tickets', async t => {
  const browser = await chromium.launch({ channel: process.env.TEST_BROWSER || undefined });
  t.after(() => browser.close());
  const page = await browser.newPage();
  const events = [], tags = [], errors = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.route('**/*', async route => {
    const request = route.request();
    const url = new URL(request.url());
    if (request.url() === google) {
      tags.push(request.url());
      return route.fulfill({ contentType: 'application/javascript', body: '/* mock tag */' });
    }
    if (url.origin !== site && url.origin !== tagOrigin) return route.abort();
    if (url.pathname === '/swg-stats/v1/events') {
      assert.equal(request.headers().origin, site);
      assert.equal(request.headers()['content-type'], 'application/json');
      assert.equal(request.headers().cookie, undefined);
      events.push(...request.postDataJSON().events);
      return route.fulfill({ status: 204 });
    }
    if (url.pathname === '/google-tag.html' || request.isNavigationRequest()) {
      const frame = url.pathname === '/google-tag.html';
      return route.fulfill({ contentType: 'text/html',
        headers: { 'Content-Security-Policy': frame ? framePolicy : hubPolicy },
        body: frame ? read('server/wwwroot/google-tag.html') : html });
    }
    if (url.pathname === '/train.js') return route.fulfill({ contentType: 'application/javascript', body: '' });
    if (['/analytics.js', '/google-tag.js'].includes(url.pathname))
      return route.fulfill({ contentType: 'application/javascript', body: read('server/wwwroot' + url.pathname) });
    return route.fulfill({ status: 204 });
  });
  await page.clock.install();
  await page.goto(site + '/train/2?t=swg-h4-v3', { referer: 'https://silverwaregames.com/private?ticket=secret' });
  const frame = page.frame({ url: tagOrigin + '/google-tag.html' });
  assert.ok(frame);
  await frame.waitForFunction(() => window.dataLayer?.length >= 4, null, { timeout: 5000 });
  assert.equal(await frame.evaluate(() => {
    try { return !!parent.document || !!localStorage; } catch { return false; }
  }), false);
  await page.evaluate(() => {
    localStorage.setItem('ticket', 'secret');
    document.addEventListener('click', e => e.preventDefault());
    for (const button of document.querySelectorAll('a.store')) button.click();
  });
  await page.clock.fastForward(16000);
  await frame.waitForFunction(() => window.dataLayer.length === 6, null, { timeout: 5000 });
  const queue = await frame.evaluate(() => window.dataLayer.map(args => Array.from(args)));
  assert.deepEqual(tags, [google]);
  assert.deepEqual(queue.filter(a => a[0] === 'event').map(a => a[1]), ['page_view', 'store_click', 'store_click']);
  assert.equal(queue[2][2].page_location, site + '/train/2');
  assert.deepEqual(events.map(e => e.event), ['page_view', 'outbound_click', 'outbound_click', 'page_view_15s']);
  assert.deepEqual(events.slice(1, 3).map(e => e.data.placement), ['header', 'download']);
  assert.ok(events.every(e => e.linkTag === 'swg-h4-v3' && e.page === '/train/2' && e.game === 'blokaroka'));
  assert.doesNotMatch(JSON.stringify([events, queue]), /secret|private/);
  assert.ok(!JSON.stringify(queue).includes(events[0].visitorId));
  await page.goto(site + '/?t=github');
  assert.equal(events.at(-1).linkTag, 'github');
  assert.equal(events.at(-1).sessionId, events[0].sessionId);
  for (const path of ['/?ticket=secret', '/?t=github&t=secret', '/#secret', '/admin', '/api/stats']) {
    await page.goto(site + path);
    assert.equal(page.frames().length, 1);
  }
  for (const [key, value, hash] of [['doNotTrack', '1', '#build'], ['globalPrivacyControl', true, '#policy']]) {
    await page.addInitScript(([key, value, hash]) => {
      if (location.hash === hash) Object.defineProperty(navigator, key, { value });
    }, [key, value, hash]);
    await page.goto(site + (key === 'doNotTrack' ? '/' : '/train/2') + hash);
    assert.equal(page.frames().length, 1);
  }
  assert.equal(events.length, 5);
  assert.deepEqual(errors, []);
});
