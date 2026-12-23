// This frame sees only the public landing and Store button information.
// It has no access to the main page, browser tickets or SWG visitor IDs.
(() => {
  const site = 'https://blokaroka.com';
  const tag = 'G-WL5FFNYJP5';
  if (window.parent === window || location.origin !== 'https://www.blokaroka.com') return;
  window.dataLayer = [];
  function gtag() { window.dataLayer.push(arguments); }
  let configured = false;
  window.addEventListener('message', ({ origin, source, data }) => {
    if (origin !== site || source !== window.parent || !data) return;
    if (data.event === 'page_view' && !configured) {
      configured = true;
      gtag('consent', 'default', {
        ad_storage: 'denied', ad_user_data: 'denied', ad_personalization: 'denied',
        analytics_storage: 'denied'
      });
      gtag('js', new Date());
      gtag('config', tag, {
        send_page_view: false, allow_google_signals: false, allow_ad_personalization_signals: false,
        page_location: site + data.pathname, page_referrer: data.referrer,
        page_title: data.pathname === '/' ? 'Blokaroka' : 'Blokaroka · Taskbar Express',
        link_tag: data.linkTag
      });
      gtag('event', 'page_view');
      const script = document.createElement('script');
      script.async = true;
      script.src = 'https://www.googletagmanager.com/gtag/js?id=' + tag;
      document.head.append(script);
    } else if (configured && data.event === 'store_click') {
      gtag('event', 'store_click', { placement: data.placement });
    }
  });
})();
