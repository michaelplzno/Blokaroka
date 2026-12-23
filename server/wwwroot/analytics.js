// One view per public landing. Browsing along the train changes the URL
// without reloading, so keep the original page and campaign for Store clicks.
(() => {
  const { origin, pathname, search, hash } = location;
  if (origin !== 'https://blokaroka.com' || !/^\/(train\/[1-9]\d*\/?)?$/.test(pathname) ||
      navigator.globalPrivacyControl || navigator.doNotTrack === '1') return;

  // Only recognize links we hand out. Never copy arbitrary URL parameters,
  // fragment text, filenames, ticket storage or form values into events.
  const query = new URLSearchParams(search);
  const linkTag = query.get('t') || '';
  if (search && (query.size !== 1 || !/^(github|swg-(article|[hg]\d{1,4}-v\d{1,6}))$/.test(linkTag))) return;
  if (hash && !['#build', '#tickets', '#policy', '#report'].includes(hash)) return;
  let referrer = '';
  try {
    const url = new URL(document.referrer);
    if (url.protocol === 'https:' || url.protocol === 'http:') referrer = url.origin;
  } catch { /* Direct visit. */ }

  function browserId(storageName, key) {
    const fresh = crypto.randomUUID();
    try {
      const storage = window[storageName];
      const saved = storage.getItem(key);
      if (/^[0-9a-f-]{36}$/.test(saved)) return saved;
      storage.setItem(key, fresh);
    } catch { /* Storage disabled. Keep the ID for this page only. */ }
    return fresh;
  }

  const visit = {
    site: 'blokaroka.com', game: 'blokaroka', platform: 'web', page: pathname, referrer, linkTag,
    visitorId: browserId('localStorage', 'blokaroka.analytics.visitor'),
    sessionId: browserId('sessionStorage', 'blokaroka.analytics.session')
  };
  function record(event, data) {
    const payload = { ...visit, event, eventId: crypto.randomUUID(), timestamp: Date.now(), data };
    fetch('/swg-stats/v1/events', {
      method: 'POST', headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ events: [payload] }), credentials: 'omit',
      referrerPolicy: 'origin', keepalive: true
    }).catch(() => {}); // A blocked collector must never interrupt a download.
  }
  record('page_view');

  // The tag gets its own origin, separate from ticket storage and the UI.
  // Only public attribution fields are sent to this exact destination.
  const tagOrigin = 'https://www.blokaroka.com';
  const frame = document.createElement('iframe');
  frame.hidden = true;
  frame.title = 'Site analytics';
  frame.sandbox = 'allow-scripts allow-same-origin';
  frame.referrerPolicy = 'no-referrer';
  frame.src = tagOrigin + '/google-tag.html';
  const pending = [];
  let ready = false;
  function google(event, placement) {
    const message = { event, pathname, referrer, linkTag, placement };
    if (ready) frame.contentWindow?.postMessage(message, tagOrigin);
    else pending.push(message);
  }
  frame.addEventListener('load', () => {
    ready = true;
    for (const message of pending.splice(0)) frame.contentWindow?.postMessage(message, tagOrigin);
  }, { once: true });
  google('page_view');
  document.body.append(frame);

  for (const button of document.querySelectorAll('a.store')) {
    const placement = button.closest('header') ? 'header' : 'download';
    function clicked(e) {
      if (e.type === 'auxclick' && e.button !== 1) return;
      record('outbound_click', { destination: 'apps.microsoft.com', placement });
      google('store_click', placement);
    }
    button.addEventListener('click', clicked);
    button.addEventListener('auxclick', clicked);
  }

  // Match the SWG dashboard's 15-second reader count. Time spent in
  // another tab doesn't count, and tab switches must not double count.
  let started, timer, visibleMs = 0;
  function readingTime() {
    clearTimeout(timer);
    const now = performance.now();
    if (started !== undefined) visibleMs += now - started;
    started = undefined;
    if (visibleMs >= 15000) {
      record('page_view_15s', { visibleMs: Math.round(visibleMs) });
      document.removeEventListener('visibilitychange', readingTime);
    } else if (!document.hidden) {
      started = now;
      timer = setTimeout(readingTime, 15000 - visibleMs);
    }
  }
  document.addEventListener('visibilitychange', readingTime);
  readingTime();
})();
