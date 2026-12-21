const cache_name = 'kinetra-lab-@VERSION@';
const files = ['./', 'index.html', 'kinetra.js', 'kinetra.wasm', 'manifest.webmanifest', 'icon-192.png', 'icon-512.png'];

self.addEventListener('install', (event) => {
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

const page_files = new Set(files.map((file) => new URL(file, self.registration.scope).href));

self.addEventListener('fetch', (event) => {
  const request = event.request;
  if (request.method !== 'GET') return;
  const url = new URL(request.url);
  url.search = '';
  if (!page_files.has(url.href)) return;
  event.respondWith(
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
