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
const runs = [
  { name: 'launcher', args: [] },
  { name: 'demo', args: ['--variant', 'demo', '--agents', '12', '--seed', '42'] },
  { name: 'dotio', args: ['--variant', 'dotio', '--difficulty', 'medium', '--seed', '42'] },
  { name: 'i4sim', args: ['--variant', 'i4sim', '--seed', '42'] },
  { name: 'evo', args: ['--variant', 'evo', '--seed', '42'] },
  { name: 'evo-river', args: ['--habitat', 'river', '--seed', '42'] },
  { name: 'reversi', args: ['--variant', 'reversi', '--seed', '42'] },
  { name: 'skatepark', args: ['--variant', 'skatepark'], frames: 30, view: { width: 640, height: 360 } },
  { name: 'evo-open-world', args: ['--habitat', 'release-world', '--seed', '42'] },
  { name: 'evo-old-link', args: ['--habitat', 'open-world', '--seed', '42'] },
];
const query = (args, count = frames) =>
  [...args, '--frames', String(count)].map((arg) => `arg=${encodeURIComponent(arg)}`).join('&');
const quiet = 1500;

const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
const context = await browser.newContext();
const count_frames = () => {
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
};
await context.addInitScript(count_frames);
let failed = false;
const rows = [];

async function run_page(url, { count = frames, view, timeout = 180000 } = {}) {
  const page = await context.newPage();
  if (view) await page.setViewportSize(view);
  const lines = [];
  const errors = [];
  page.on('console', (message) => (message.type() === 'error' ? errors : lines).push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const start = Date.now();
  await page.goto(url);
  const deadline = start + timeout;
  let state = { frames: 0, last: 0, longest: 0, now: 0 };
  const ended = () => state.frames >= count && state.now - state.last > quiet;
  while (!ended() && errors.length === 0 && Date.now() < deadline) {
    await page.waitForTimeout(250);
    state = await page.evaluate(() => ({ ...window.__smoke, now: performance.now() }));
  }
  const seconds = (Date.now() - start) / 1000;
  const ok = errors.length === 0 && ended();
  return { page, lines, errors, seconds, frames: state.frames, longest: state.longest / 1000, ok };
}

for (const run of runs) {
  const result = await run_page(`${base}?${query(run.args, run.frames)}`, { count: run.frames, view: run.view });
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

async function card_check() {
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
  const pictures = [130, 568, 1006, 1444].map((x) => ({ x: x + 40, y: 440, width: 260, height: 160 }));
  const checks = {};
  await after_frames(30);
  const counts = [];
  for (const clip of pictures) counts.push(await colors(clip));
  checks['cards: every still drawn'] = counts.every((count) => count >= 8) ? 'ok' : `colors per picture ${counts.join(', ')}`;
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

async function exit_check() {
  const page = await context.newPage();
  const view = { width: 1280, height: 800 };
  await page.setViewportSize(view);
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const args = ['--variant', 'demo', '--seed', '42', '--frames', '100000'];
  await page.goto(`${base}?${args.map((arg) => `arg=${encodeURIComponent(arg)}`).join('&')}`);
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const after_frames = async (count) => {
    const target = (await drawn()) + count;
    const deadline = Date.now() + 60000;
    while ((await drawn()) < target && errors.length === 0 && Date.now() < deadline) await page.waitForTimeout(100);
    return (await drawn()) >= target;
  };
  const pixels = async (clip) => {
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
      return [...new Uint32Array(context2d.getImageData(0, 0, image.width, image.height).data.buffer)];
    }, png);
  };
  const colors = async (clip) => new Set(await pixels(clip)).size;
  const near = (a, b) => [0, 8, 16].every((shift) => Math.abs(((a >>> shift) & 255) - ((b >>> shift) & 255)) <= 16);
  const until = async (test, count) => {
    for (let frame = 0; frame < count && errors.length === 0; frame += 2) {
      if (await test()) return true;
      if (!(await after_frames(2))) return false;
    }
    return test();
  };
  const checks = {};
  await after_frames(30);
  const lab_title = await page.title();
  await page.mouse.move(view.width - 1, view.height - 1);
  await page.focus('#canvas');
  await page.keyboard.press('Control');
  const scale = Math.min(2, view.width / 228, view.height / 440);
  const panel_left = view.width / 2 - (208 / 2) * scale;
  const middle = Math.round(view.height / 2);
  const panel_bottom = async () => {
    const line = await pixels({ x: Math.round(panel_left + 4 * scale), y: 0, width: 1, height: view.height });
    let bottom = middle;
    while (bottom + 1 < line.length && near(line[bottom + 1], line[middle])) bottom += 1;
    return bottom;
  };
  let bottom = -1;
  const settled = await until(async () => {
    const seen = await panel_bottom();
    const same = seen === bottom && seen > middle && seen + 1 < view.height;
    bottom = seen;
    return same;
  }, 60);
  const exit = { x: view.width / 2 + (176 - 208 / 2) * scale, y: bottom + 1 - (22 - 3) * scale };
  const button = {
    x: Math.round(exit.x - 8 * scale),
    y: Math.round(exit.y - 4 * scale),
    width: Math.round(16 * scale),
    height: Math.round(8 * scale),
  };
  const unlit = (await pixels(button)).join();
  await page.mouse.move(exit.x, exit.y);
  const lit = settled && (await until(async () => (await pixels(button)).join() !== unlit, 30));
  if (lit) await page.mouse.click(exit.x, exit.y);
  const in_menu = lit && (await until(async () => (await page.title()) === 'Launcher', 60));
  const running = await after_frames(10);
  const menu_title = await page.title();
  const menu_scale = Math.min(2, view.width / 480, view.height / 360);
  const menu_button = { y: 12 * menu_scale, width: 110 * menu_scale, height: 24 * menu_scale };
  const exit_colors = await colors({ ...menu_button, x: view.width - (12 + 110) * menu_scale });
  const launcher_colors = await colors({ ...menu_button, x: 12 * menu_scale });
  const leave_failure = !settled
    ? 'the settings panel did not settle after Control'
    : !lit
      ? `no button lit under the pointer at ${Math.round(exit.x)}, ${Math.round(exit.y)}`
      : `title ${menu_title}, ${running ? 'running' : 'the loop stopped'}`;
  checks['exit: the lab ran'] = lab_title !== 'Launcher' ? 'ok' : 'the page opened on the menu';
  checks['exit: EXIT lands in the menu'] = in_menu && running && menu_title === 'Launcher' ? 'ok' : leave_failure;
  checks['exit: the menu shows no EXIT'] = !in_menu
    ? 'not in the menu'
    : launcher_colors <= 4
      ? `${launcher_colors} colors on the menu's left button, so the spot proves nothing`
      : exit_colors <= 4
        ? 'ok'
        : `${exit_colors} colors where EXIT would be`;
  checks['exit: no error'] = errors.length === 0 ? 'ok' : errors.join('; ');
  await page.close();
  return checks;
}


const hold_frames = () => {
  const request = window.requestAnimationFrame.bind(window);
  const held = [];
  let holding = false;
  window.requestAnimationFrame = (callback) => (holding ? held.push(callback) : request(callback));
  window.__hold = (hold) => {
    holding = hold;
    if (!hold) for (const callback of held.splice(0)) request(callback);
  };
};

async function watch_check() {
  const start = Date.now();
  const parts = { load: 0, ride: 0, open: 0, frames: 0, pictures: 0 };
  let marked = start;
  const spent = (part) => {
    const now = Date.now();
    parts[part] += (now - marked) / 1000;
    marked = now;
  };
  const page = await context.newPage();
  await page.addInitScript(hold_frames);
  const view = { width: 640, height: 360 };
  await page.setViewportSize(view);
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  await page.goto(`${base}?${query(['--variant', 'skatepark'], 100000)}`);
  const until = async (test) => {
    const deadline = Date.now() + 60000;
    while (errors.length === 0 && Date.now() < deadline) {
      if (await test()) return true;
      await page.waitForTimeout(100);
    }
    return false;
  };
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const after_frames = async (count) => {
    const target = (await drawn()) + count;
    return until(async () => (await drawn()) >= target);
  };
  const picture = async (clip) => {
    await page.evaluate(() => window.__hold(true));
    const png = await page.screenshot({ clip });
    await page.evaluate(() => window.__hold(false));
    return png;
  };
  const colors = async (png) =>
    page.evaluate(async (data) => {
      const image = new Image();
      image.src = `data:image/png;base64,${data}`;
      await image.decode();
      const canvas = document.createElement('canvas');
      canvas.width = image.width;
      canvas.height = image.height;
      const context2d = canvas.getContext('2d');
      context2d.drawImage(image, 0, 0);
      return new Set(new Uint32Array(context2d.getImageData(0, 0, image.width, image.height).data.buffer)).size;
    }, png.toString('base64'));
  const middle = { x: 120, y: 120, width: 400, height: 180 };
  const beside_the_strip = { x: 280, y: 180, width: 240, height: 95 };
  const checks = {};
  const loaded = await until(async () => (await page.title()) === 'Skatepark');
  spent('load');
  const rode = loaded && (await after_frames(5));
  spent('ride');
  await page.focus('#canvas');
  await page.keyboard.press('v');
  const opened = rode && (await until(async () => (await page.title()) === 'Skatepark: watch'));
  spent('open');
  const running = await after_frames(5);
  spent('frames');
  const first = await picture(middle);
  spent('pictures');
  const scenes = [];
  while (scenes.length < 3 && (await after_frames(5))) {
    spent('frames');
    scenes.push(await picture(beside_the_strip));
    spent('pictures');
  }
  const moved = scenes.length === 3 && scenes.every((scene, at) => at === 0 || !scene.equals(scenes[at - 1]));
  const seen = await colors(first);
  checks['watch: V opens WATCH'] = opened ? 'ok' : `title ${await page.title()}`;
  checks['watch: the park is drawn'] = !opened ? 'not in WATCH' : running && seen >= 1500 ? 'ok' : `${seen} colors in the middle`;
  checks['watch: the picture moves'] = !opened ? 'not in WATCH' : moved ? 'ok' : 'two pictures of the scene 5 frames apart were the same';
  checks['watch: no error'] = errors.length === 0 ? 'ok' : errors.join('; ');
  await page.close();
  const told = Object.entries(parts).map(([part, seconds]) => `${part} ${seconds.toFixed(1)}`).join(', ');
  console.log(`  watch: ${seen} colors in ${((Date.now() - start) / 1000).toFixed(1)} s (${told})`);
  return checks;
}

async function compare_check(view) {
  const phone = await browser.newContext({ viewport: view, hasTouch: true, deviceScaleFactor: 1 });
  await phone.addInitScript(count_frames);
  const page = await phone.newPage();
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const args = ['--variant', 'i4sim', '--seed', '42', '--frames', '100000'];
  await page.goto(`${base}?${args.map((arg) => `arg=${encodeURIComponent(arg)}`).join('&')}`);
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const after_frames = async (count) => {
    const target = (await drawn()) + count;
    const deadline = Date.now() + 60000;
    while ((await drawn()) < target && errors.length === 0 && Date.now() < deadline) await page.waitForTimeout(100);
    return (await drawn()) >= target;
  };
  const shot = (rect) => page.screenshot({ clip: rect });
  const until_changed = async (rect, before, count) => {
    for (let frame = 0; frame < count && errors.length === 0; frame += 2) {
      if (!before.equals(await shot(rect))) return true;
      if (!(await after_frames(2))) return false;
    }
    return !before.equals(await shot(rect));
  };
  const seen = () =>
    page.evaluate(() => {
      const canvas = document.querySelector('#canvas').getBoundingClientRect();
      const visual = window.visualViewport;
      return {
        left: Math.max(canvas.left, visual ? visual.offsetLeft : 0),
        top: Math.max(canvas.top, visual ? visual.offsetTop : 0),
        right: Math.min(canvas.right, visual ? visual.offsetLeft + visual.width : window.innerWidth),
        bottom: Math.min(canvas.bottom, visual ? visual.offsetTop + visual.height : window.innerHeight),
      };
    });
  const inside = (rect, area) =>
    rect.x >= area.left &&
    rect.y >= area.top &&
    rect.x + rect.width <= area.right &&
    rect.y + rect.height <= area.bottom;
  const steady = async (rect) => {
    const first = await shot(rect);
    await after_frames(5);
    return first.equals(await shot(rect));
  };
  const center = (rect) => ({ x: rect.x + rect.width / 2, y: rect.y + rect.height / 2 });
  const toolbar_cell = { x: 229, y: 3, width: 70, height: 18 };
  const width = Math.min(320, view.width - 16);
  const left = Math.min(toolbar_cell.x, Math.max(8, view.width - 8 - width));
  const choices = 6;
  const pitch = Math.min(Math.max((view.height - 134) / choices, 26), 38);
  const row = (index) => ({ x: left + 12, y: 74 + pitch * index, width: width - 24, height: pitch - 4 });
  const start_row = { x: left + 12, y: 74 + pitch * choices + 4, width: width - 24, height: 36 };
  const size = `${view.width}x${view.height}`;
  const checks = {};
  await after_frames(30);
  await page.focus('#canvas');
  const wide = view.width > view.height;
  await page.touchscreen.tap(view.width * (wide ? 0.6 : 0.35), view.height * (wide ? 0.5 : 0.6));
  await after_frames(10);
  await page.keyboard.press('Enter');
  await after_frames(10);
  await page.keyboard.press('Enter');
  await after_frames(60);
  const visible = await seen();
  const cell_unlit = await shot(toolbar_cell);
  const start_closed = await shot(start_row);
  const tap = async (rect) => {
    const point = center(rect);
    await page.touchscreen.tap(point.x, point.y);
  };
  await tap(toolbar_cell);
  const chooser = (await until_changed(start_row, start_closed, 60)) && (await steady(start_row));
  const start_open = await shot(start_row);
  await tap(row(1));
  await after_frames(6);
  await tap(start_row);
  const split = chooser && (await until_changed(start_row, start_open, 60));
  await after_frames(10);
  const end_steady = await steady(toolbar_cell);
  const cell_end = await shot(toolbar_cell);
  const middle = { x: view.width / 2 - 20, y: view.height / 2 - 20, width: 40, height: 40 };
  const between = await shot(middle);
  await tap(toolbar_cell);
  const ended =
    split &&
    end_steady &&
    (await until_changed(toolbar_cell, cell_end, 60)) &&
    (await until_changed(middle, between, 60));
  checks[`compare ${size}: START inside the window`] = inside(start_row, visible)
    ? 'ok'
    : `START ${JSON.stringify(start_row)} outside ${JSON.stringify(visible)}`;
  checks[`compare ${size}: END inside the window`] = inside(toolbar_cell, visible)
    ? 'ok'
    : `END ${JSON.stringify(toolbar_cell)} outside ${JSON.stringify(visible)}`;
  checks[`compare ${size}: a tap on COMPARE opens the chooser`] = chooser ? 'ok' : 'nothing changed at START';
  checks[`compare ${size}: a tap on START splits the window`] = split ? 'ok' : 'the chooser stayed at START';
  checks[`compare ${size}: the cell shows END`] = !end_steady
    ? 'the cell changed from frame to frame'
    : cell_end.equals(cell_unlit)
      ? 'the cell kept its look'
      : 'ok';
  checks[`compare ${size}: a tap on END closes the split`] = ended ? 'ok' : 'the cell or the measures between the halves stayed';
  checks[`compare ${size}: no error`] = errors.length === 0 ? 'ok' : errors.join('; ');
  await phone.close();
  return checks;
}

async function gif_check() {
  const phone = await browser.newContext({ viewport: { width: 390, height: 844 }, hasTouch: true });
  await phone.addInitScript(count_frames);
  const page = await phone.newPage();
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const args = ['--variant', 'demo', '--scenario', 'crossing', '--seed', '42', '--frames', '100000'];
  await page.goto(`${base}?${args.map((arg) => `arg=${encodeURIComponent(arg)}`).join('&')}`);
  const drawn = () => page.evaluate(() => window.__smoke.frames);
  const deadline = Date.now() + 60000;
  while ((await drawn()) < 60 && errors.length === 0 && Date.now() < deadline) await page.waitForTimeout(100);
  await page.focus('#canvas');
  const saved = async (press) => {
    const handed = page.waitForEvent('download', { timeout: 60000 }).catch(() => null);
    const start = Date.now();
    await press();
    const download = await handed;
    if (!download) return 'no download';
    const seconds = (Date.now() - start) / 1000;
    const name = download.suggestedFilename();
    const bytes = await readFile(await download.path());
    const whole = bytes.subarray(0, 6).toString('latin1') === 'GIF89a' && bytes.at(-1) === 0x3b;
    console.log(
      `  ${name}: ${bytes.readUInt16LE(6)}x${bytes.readUInt16LE(8)}, ${bytes.length} bytes after ${seconds.toFixed(1)} s`,
    );
    return name.endsWith('-demo.gif') && whole ? 'ok' : `${name} is no whole GIF`;
  };
  const checks = {
    'gif: a tap on GIF downloads a GIF': await saved(() => page.touchscreen.tap(105, 12)),
    'gif: F9 downloads a GIF': await saved(() => page.keyboard.press('F9')),
  };
  checks['gif: no error'] = errors.length === 0 ? 'ok' : errors.join('; ');
  await phone.close();
  return checks;
}

for (const [name, state] of Object.entries(await gif_check())) {
  console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
  rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
  failed ||= state !== 'ok';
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

for (const [name, state] of Object.entries(await exit_check())) {
  console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
  rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
  failed ||= state !== 'ok';
}

for (const [name, state] of Object.entries(await watch_check())) {
  console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
  rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
  failed ||= state !== 'ok';
}

for (const view of [
  { width: 390, height: 844 },
  { width: 844, height: 390 },
]) {
  for (const [name, state] of Object.entries(await compare_check(view))) {
    console.log(`${state === 'ok' ? 'PASS' : 'FAIL'} ${name}${state === 'ok' ? '' : `: ${state}`}`);
    rows.push(`| ${name} | ${state === 'ok' ? 'pass' : 'FAIL'} | | | |`);
    failed ||= state !== 'ok';
  }
}

if (site) {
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
