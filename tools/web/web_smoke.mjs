// The browser smoke test of Lab's web page (tools/web/README.md): serves a directory with the
// launcher's page, opens it in headless Chromium once for the launcher and once for each lab,
// each with a frame limit, and fails unless each draws its frames and ends its loop without a
// console error. On the web the launcher's loop never returns to main() (Kinetra's
// detail::run_frames), so main() prints no frames line: the script counts the frames the
// page asks the browser for (requestAnimationFrame), and a loop that ended asks for no more.
// It also reports the longest frame, which for Evo's meadow is its school on the page's one
// thread (PREPARING EVO); `--variant evo` opens on Ada's line, which needs no school.
// With --site it also checks what makes the published page installable: the manifest, the
// service worker, and a second load that draws with the network off.
//
//   node tools/web/web_smoke.mjs build-web            # the build: kinetra.html
//   node tools/web/web_smoke.mjs dist/web --site      # the packaged site: index.html
//
// Needs the `playwright` package and its Chromium; WebGL 2 runs on SwiftShader. Writes a
// Markdown table of the runs to the file in $GITHUB_STEP_SUMMARY when that is set.
import { createServer } from 'node:http';
import { appendFile, readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const root = resolve(process.argv[2] ?? 'build-web');
const site = process.argv.includes('--site');
const page_name = site ? 'index.html' : 'kinetra.html';
const types = {
  '.html': 'text/html',
  '.js': 'text/javascript',
  '.wasm': 'application/wasm',
  '.webmanifest': 'application/manifest+json',
  '.png': 'image/png',
};
const server = createServer(async (request, response) => {
  let pathname = decodeURIComponent(new URL(request.url, 'http://x').pathname);
  if (pathname.endsWith('/')) pathname += 'index.html';
  const path = join(root, pathname);
  // Only files inside the served directory.
  if (path !== root && !path.startsWith(root + sep)) {
    response.writeHead(404).end();
    return;
  }
  try {
    const body = await readFile(path);
    response.writeHead(200, { 'Content-Type': types[extname(path)] ?? 'application/octet-stream' });
    response.end(body);
  } catch {
    response.writeHead(404).end();
  }
});
await new Promise((done) => server.listen(0, '127.0.0.1', done));
const base = `http://127.0.0.1:${server.address().port}/${site ? '' : page_name}`;

const frames = 120;
// The launcher alone, then each lab as the launcher starts it, with the seeds of the native
// smoke tests (launcher/CMakeLists.txt).
const runs = [
  { name: 'launcher', args: [] },
  { name: 'demo', args: ['--variant', 'demo', '--agents', '12', '--seed', '42'] },
  { name: 'dotio', args: ['--variant', 'dotio', '--difficulty', 'medium', '--seed', '42'] },
  { name: 'i4sim', args: ['--variant', 'i4sim', '--seed', '42'] },
  { name: 'evo', args: ['--variant', 'evo', '--seed', '42'] },
  { name: 'evo-school', args: ['--habitat', 'meadow', '--seed', '42'] },
];
const query = (args) =>
  [...args, '--frames', String(frames)].map((arg) => `arg=${encodeURIComponent(arg)}`).join('&');
// How long a loop asks for no frame before it counts as ended, in milliseconds.
const quiet = 1500;

const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
const context = await browser.newContext();
// Counts the page's frames and times the longest, before the page's own scripts run.
await context.addInitScript(() => {
  const request = window.requestAnimationFrame.bind(window);
  window.__smoke = { frames: 0, last: 0, longest: 0 };
  window.requestAnimationFrame = (callback) =>
    request((time) => {
      const smoke = window.__smoke;
      const start = performance.now();
      smoke.frames += 1;
      try {
        callback(time);
      } finally {
        smoke.last = performance.now();
        smoke.longest = Math.max(smoke.longest, smoke.last - start);
      }
    });
});
let failed = false;
const rows = [];

// Opens `url` and waits until its loop drew its frames and ended, an error, or the deadline.
async function run_page(url, timeout = 180000) {
  const page = await context.newPage();
  const lines = [];
  const errors = [];
  page.on('console', (message) => (message.type() === 'error' ? errors : lines).push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const start = Date.now();
  await page.goto(url);
  const deadline = start + timeout;
  let state = { frames: 0, last: 0, longest: 0, now: 0 };
  const ended = () => state.frames >= frames && state.now - state.last > quiet;
  while (!ended() && errors.length === 0 && Date.now() < deadline) {
    await page.waitForTimeout(250);
    state = await page.evaluate(() => ({ ...window.__smoke, now: performance.now() }));
  }
  const seconds = (Date.now() - start) / 1000;
  const ok = errors.length === 0 && ended();
  return { page, lines, errors, seconds, frames: state.frames, longest: state.longest / 1000, ok };
}

for (const run of runs) {
  const result = await run_page(`${base}?${query(run.args)}`);
  const summary = `${result.frames} frames in ${result.seconds.toFixed(1)} s, longest ${result.longest.toFixed(2)} s`;
  console.log(`${result.ok ? 'PASS' : 'FAIL'} ${run.name} (${summary})`);
  for (const line of result.lines.filter((line) => !line.includes('GL Driver Message'))) console.log(`  ${line}`);
  for (const line of result.errors) console.log(`  error: ${line}`);
  rows.push(
    `| ${run.name} | ${result.ok ? 'pass' : 'FAIL'} | ${result.frames} | ${result.seconds.toFixed(1)} | ${result.longest.toFixed(2)} |`,
  );
  failed ||= !result.ok;
  await result.page.close();
}

// The time keys (SMB-M87/Kinetra-Lab#728) on a page that keeps running: Demo's Crossing, whose
// camera stands still while its agents walk through the middle of the view. Space must pause
// the drawn scene and play it again, so the keys reach the application. The page cannot scroll
// because the shell's html and body hide their overflow (resources/web/shell.html); the scroll
// check guards that style, not a handler of the key.
async function key_check() {
  const page = await context.newPage();
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const args = ['--variant', 'demo', '--scenario', 'crossing', '--seed', '42', '--frames', '100000'];
  await page.goto(`${base}?${args.map((arg) => `arg=${encodeURIComponent(arg)}`).join('&')}`);
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const after_frames = async (count) => {
    const target = (await drawn()) + count;
    const deadline = Date.now() + 60000;
    while ((await drawn()) < target && errors.length === 0 && Date.now() < deadline) await page.waitForTimeout(100);
  };
  // The middle of the view, clear of the toolbar, the statistics, the hints and the touch controls.
  const view = page.viewportSize();
  const clip = { x: view.width / 4, y: view.height / 4, width: view.width / 2, height: view.height / 2 };
  const pair = async () => {
    const first = await page.screenshot({ clip });
    await after_frames(5);
    return !first.equals(await page.screenshot({ clip }));
  };
  const scrolled = () => page.evaluate(() => window.scrollX !== 0 || window.scrollY !== 0);
  const checks = {};
  await after_frames(30);
  await page.focus('#canvas');
  const moving = await pair();
  await page.keyboard.press('Space');
  await after_frames(3);
  const still = !(await pair());
  await page.keyboard.press('t');
  await page.keyboard.press('v');
  await after_frames(3);
  await page.keyboard.press('Space');
  await after_frames(3);
  const playing = await pair();
  checks['keys: the scene moves'] = moving ? 'ok' : 'two frames 5 apart were the same before Space';
  checks['keys: Space pauses'] = still ? 'ok' : 'the scene moved after Space';
  checks['keys: Space plays again'] = playing ? 'ok' : 'the scene stood still after the second Space';
  checks['keys: no scroll'] = (await scrolled()) ? 'the page scrolled' : 'ok';
  checks['keys: no error'] = errors.length === 0 ? 'ok' : errors.join('; ');
  await page.close();
  return checks;
}

// The launcher's cards (#937) in a 1920 x 1080 page, whose menu has the layout of
// docs/media/launcher.png: the application list shows every lab's still, and on Demo's page
// the overlay of the card under the pointer plays its scene. The rectangles are measured on
// that screenshot; a change of kinetra::MenuLayout moves them.
async function card_check() {
  // A context's newPage() takes no options, so the size is set before the page loads.
  const page = await context.newPage();
  await page.setViewportSize({ width: 1920, height: 1080 });
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  await page.goto(`${base}?${['--seed', '42', '--frames', '100000'].map((arg) => `arg=${encodeURIComponent(arg)}`).join('&')}`);
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const after_frames = async (count) => {
    const target = (await drawn()) + count;
    const deadline = Date.now() + 60000;
    while ((await drawn()) < target && errors.length === 0 && Date.now() < deadline) await page.waitForTimeout(100);
  };
  // Distinct colors in a rectangle of the page: a still has many, a card's flat fill one.
  const colors = async (clip) => {
    const png = (await page.screenshot({ clip })).toString('base64');
    return page.evaluate(async (data) => {
      const image = new Image();
      image.src = `data:image/png;base64,${data}`;
      await image.decode();
      const canvas = document.createElement('canvas');
      canvas.width = image.width;
      canvas.height = image.height;
      const context2d = canvas.getContext('2d');
      context2d.drawImage(image, 0, 0);
      const pixels = new Uint32Array(context2d.getImageData(0, 0, image.width, image.height).data.buffer);
      return new Set(pixels).size;
    }, png);
  };
  // The middle of each card's picture on the first page, DEMO to EVO.
  const pictures = [130, 568, 1006, 1444].map((x) => ({ x: x + 40, y: 440, width: 260, height: 160 }));
  const checks = {};
  await after_frames(30);
  const counts = [];
  for (const clip of pictures) counts.push(await colors(clip));
  checks['cards: every still drawn'] = counts.every((count) => count >= 8) ? 'ok' : `colors per picture ${counts.join(', ')}`;
  // DEMO opens Demo's page on its last page; the pointer then rests on its first card, FLEET,
  // whose overlay plays the scene once its preview has drawn.
  await page.mouse.move(303, 560);
  await after_frames(5);
  await page.mouse.click(303, 560);
  await after_frames(10);
  await page.mouse.move(303, 1);
  await page.mouse.move(303, 560);
  await after_frames(60);
  const overlay = { x: 100, y: 360, width: 440, height: 260 };
  const first = await page.screenshot({ clip: overlay });
  await after_frames(10);
  checks['cards: the overlay plays'] = first.equals(await page.screenshot({ clip: overlay }))
    ? 'two frames 10 apart were the same in the overlay'
    : 'ok';
  checks['cards: no error'] = errors.length === 0 ? 'ok' : errors.join('; ');
  await page.close();
  return checks;
}

for (const [name, state] of Object.entries(await key_check())) {
  console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
  rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
  failed ||= state !== 'ok';
}

for (const [name, state] of Object.entries(await card_check())) {
  console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
  rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
  failed ||= state !== 'ok';
}

if (site) {
  // Installable: the manifest the page links, and a service worker that controls a reload.
  const result = await run_page(`${base}?${query(runs[2].args)}`);
  const manifest = await result.page.evaluate(async () => {
    const link = document.querySelector('link[rel="manifest"]');
    if (!link) return 'no manifest link';
    const response = await fetch(link.href);
    const json = response.ok ? await response.json() : null;
    return json && json.name && json.icons?.length ? 'ok' : `manifest ${response.status}`;
  });
  const worker = await result.page.evaluate(async () => {
    if (!('serviceWorker' in navigator)) return 'no service worker support';
    const registration = await navigator.serviceWorker.ready;
    return registration.active ? 'ok' : 'no active worker';
  });
  await result.page.close();
  // Offline: everything the page needs comes from the worker's cache.
  await context.setOffline(true);
  const offline = await run_page(`${base}?${query(runs[2].args)}`);
  await context.setOffline(false);
  await offline.page.close();
  const checks = {
    manifest,
    'service worker': worker,
    offline: offline.ok ? 'ok' : offline.errors.join('; ') || `${offline.frames} frames`,
  };
  for (const [name, state] of Object.entries(checks)) {
    console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
    rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
    failed ||= state !== 'ok';
  }
}

await browser.close();
server.close();
if (process.env.GITHUB_STEP_SUMMARY) {
  const title = site ? 'The packaged site' : 'The web build';
  await appendFile(
    process.env.GITHUB_STEP_SUMMARY,
    `### ${title} in headless Chromium\n| Run | Result | Frames | Seconds | Longest frame (s) |\n| --- | --- | ---: | ---: | ---: |\n${rows.join('\n')}\n\n`,
  );
}
process.exit(failed ? 1 : 0);
