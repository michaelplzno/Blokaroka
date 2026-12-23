// Exercise the real hub assets without contacting the public train or analytics.
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync, existsSync } = require('node:fs');
const { join } = require('node:path');
const { chromium } = require('playwright');

test('the station bell is opt-in, replayable and separate from train navigation', async t => {
  const browser = await chromium.launch({ channel: process.env.TEST_BROWSER || undefined });
  t.after(() => browser.close());
  const root = join(__dirname, '../server/wwwroot');
  const html = readFileSync(join(root, 'index.html'), 'utf8')
    .replace('{{edition}}', 'Windows').replace('{{analytics}}', '')
    .replaceAll('{{storeUrl}}', 'https://apps.microsoft.com/detail/9n1chd6cdjdc');
  const cars = ['rocket', 'duck', 'overhang'].map((name, i) =>
    ({ number: i + 1, cargo: require('./cars/' + name + '.json') }));
  const page = await browser.newPage();
  const errors = [];
  page.on('pageerror', error => errors.push(error.message));
  await page.route('**/*', route => {
    const path = new URL(route.request().url()).pathname;
    if (route.request().isNavigationRequest())
      return route.fulfill({ contentType: 'text/html', body: html });
    if (path === '/api/train') return route.fulfill({ json: cars });
    if (path === '/api/stats')
      return route.fulfill({ json: { cars: 3, bloks: 28, carsLast24Hours: 3 } });
    const file = join(root, path);
    return existsSync(file) ? route.fulfill({ path: file }) : route.abort();
  });

  for (const width of [1280, 940, 390, 320]) {
    const reduced = width === 320;
    await page.setViewportSize({ width, height: 900 });
    await page.emulateMedia({ reducedMotion: reduced ? 'reduce' : 'no-preference' });
    await page.goto('https://blokaroka.com/train/2');
    await page.getByText('Car #2', { exact: true }).waitFor();
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth), width);
    const img = page.locator('#ring img');
    assert.ok(await img.evaluate((el, ext) => el.currentSrc.endsWith(ext) &&
      el.naturalWidth === 70, reduced ? 'signal.png' : 'signal.gif'));
    assert.equal(await page.locator('#bell').evaluate(audio => audio.paused), true);
    if (process.env.SIGNAL_PREVIEW)
      await page.screenshot({ path: join(process.env.SIGNAL_PREVIEW, width + '.png') });
    // Compare the settled lamp to the first beat after ringing it again.
    const checkMotion = width === 1280 || reduced;
    if (checkMotion) await page.waitForTimeout(2500);
    const still = checkMotion && await img.screenshot();
    await img.click();
    await page.waitForFunction(() => document.querySelector('#bell').currentTime > 0);
    if (checkMotion) assert.equal(still.equals(await img.screenshot()), reduced);
    await page.getByRole('button', { name: 'Ring the bell' }).press('Enter');
    await page.waitForFunction(() => document.querySelector('#bell').ended);
    assert.equal(await page.locator('#bellStatus').innerText(), '');
    assert.equal(await page.locator('#status').innerText(), 'Car #2');
    await page.locator('#newer').click();
    await page.getByText('Car #3', { exact: true }).waitFor();
  }
  assert.deepEqual(errors, []);
});
