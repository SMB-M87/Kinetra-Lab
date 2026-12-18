// The service worker of the published site (tools/release/package_web.sh): keeps the page's
// files in a cache named after the build, so the page runs offline and installs to a home
// screen. A new build brings a new sw.js, which fills its own cache and drops the old one.
const cache_name = 'kinetra-lab-@VERSION@';
const files = ['./', 'index.html', 'kinetra.js', 'kinetra.wasm', 'manifest.webmanifest', 'icon-192.png', 'icon-512.png'];

self.addEventListener('install', (event) => {
  // Around the browser's HTTP cache, which Pages fills for ten minutes: a version deployed
  // within them would otherwise cache the previous version's script or WebAssembly.
  const requests = files.map((file) => new Request(file, { cache: 'reload' }));
  event.waitUntil(caches.open(cache_name).then((cache) => cache.addAll(requests)).then(() => self.skipWaiting()));
});

self.addEventListener('activate', (event) => {
  event.waitUntil(
    caches
      .keys()
      .then((names) => Promise.all(names.filter((name) => name !== cache_name).map((name) => caches.delete(name))))
      .then(() => self.clients.claim()),
  );
});

// Network first, the cache when offline: the site's root shows main's newest merge
// (SMB-M87/Kinetra-Lab#1013), so a new publication must never be hidden behind an older build
// in the cache. Asked with no-cache, so the browser's HTTP cache, which Pages fills for ten
// minutes, revalidates too; a page file that arrives also refreshes the cache, so offline gets
// the last build seen. Only the page's own files are answered: every other request of the site
// (/progress/ and its clips, /coverage/, a slash-less /progress that Pages redirects) goes to the
// network untouched, with its redirect mode and headers. The query (?arg=...) selects a world,
// not a file, so it is ignored.
const page_files = new Set(files.map((file) => new URL(file, self.registration.scope).href));

self.addEventListener('fetch', (event) => {
  const request = event.request;
  if (request.method !== 'GET') return;
  const url = new URL(request.url);
  url.search = '';
  if (!page_files.has(url.href)) return;
  event.respondWith(
    // A navigation's Request cannot be copied with options, so the fetch is made from its URL;
    // the page's files are plain files that Pages serves without a redirect, and a redirected
    // answer falls back to the request as the browser made it.
    fetch(request.url, { cache: 'no-cache', credentials: 'same-origin' })
      .then((response) => {
        if (response.redirected) return fetch(request);
        if (response.ok) {
          const copy = response.clone();
          event.waitUntil(caches.open(cache_name).then((cache) => cache.put(url.href, copy)));
        }
        return response;
      })
      .catch(() => caches.match(url.href).then((cached) => cached ?? Response.error())),
  );
});
