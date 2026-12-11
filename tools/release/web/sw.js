// The service worker of the published site (tools/release/package_web.sh): keeps the page's
// files in a cache named after the version, so the page runs offline and installs to a home
// screen. A new version brings a new sw.js, which fills its own cache and drops the old one;
// an open page gets it at its next load.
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

// Cache first: the files of one version never change. The query (?arg=...) selects a world,
// not a file, so it is ignored.
self.addEventListener('fetch', (event) => {
  const request = event.request;
  if (request.method !== 'GET' || new URL(request.url).origin !== self.location.origin) return;
  event.respondWith(caches.match(request, { ignoreSearch: true }).then((cached) => cached ?? fetch(request)));
});
