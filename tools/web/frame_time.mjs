import { createServer } from 'node:http';
import { appendFile, readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { parseArgs } from 'node:util';
import { chromium } from 'playwright';

const { values: options, positionals } = parseArgs({
  allowPositionals: true,
  options: {
    site: { type: 'boolean', default: false },
    seconds: { type: 'string', default: '20' },
    runs: { type: 'string', default: '3' },
    slow: { type: 'string', default: '4' },
    seed: { type: 'string', default: '42' },
    only: { type: 'string', multiple: true, default: [] },
    out: { type: 'string', default: '' },
    shots: { type: 'string', default: '' },
  },
});
const root = resolve(positionals[0] ?? 'build-web');
const number = (name) => {
  const value = Number(options[name]);
  if (!(value > 0)) throw new Error(`--${name} takes a number above 0`);
  return value;
};
const seconds = number('seconds');
const runs = number('runs');
const slow = number('slow');

const river = 'RIVER';
const worlds = [
  { name: 'ONE LINE', args: ['--habitat', 'one-line'] },
  { name: river, args: ['--habitat', 'river'] },
  { name: 'MAZE', args: ['--habitat', 'maze'] },
  { name: 'RIFT', args: ['--habitat', 'rift'] },
  { name: 'OPEN WORLD', args: ['--habitat', 'release-world'] },
  { name: 'ONE LINE, late', args: ['--habitat', 'one-line', '--after', '1200', '--seed', '3'] },
  { name: 'ONE LINE, late, zoomed out', args: ['--habitat', 'one-line', '--after', '1200', '--seed', '3'], out: true },
  { name: 'RIVER, late', args: ['--habitat', 'river', '--after', '900', '--seed', '9'] },
  { name: 'MAZE, late', args: ['--habitat', 'maze', '--after', '900'] },
].filter((world) => options.only.length === 0 || options.only.includes(world.name));
if (worlds.length === 0) throw new Error(`--only names no world: ${options.only.join(', ')}`);

const marks = { median: { pass: 5, fail: 8 }, high: { pass: 8, fail: 12 } };
const verdict = ({ median, high }) => {
  if (median > marks.median.fail || high > marks.high.fail) return 'fail';
  return median <= marks.median.pass && high <= marks.high.pass ? 'pass' : 'between';
};

const types = {
  '.html': 'text/html',
  '.js': 'text/javascript',
  '.wasm': 'application/wasm',
  '.webmanifest': 'application/manifest+json',
  '.png': 'image/png',
};
const server = createServer(async (request, response) => {
  const pathname = decodeURIComponent(new URL(request.url, 'http://x').pathname);
  const path = join(root, pathname.endsWith('/') ? pathname + 'index.html' : pathname);
  try {
    if (!path.startsWith(root + sep)) throw new Error('outside the site');
    const body = await readFile(path);
    response.writeHead(200, { 'Content-Type': types[extname(path)] ?? 'application/octet-stream' });
    response.end(body);
  } catch {
    response.writeHead(404).end();
  }
});
await new Promise((done) => server.listen(0, '127.0.0.1', done));
const base = `http://127.0.0.1:${server.address().port}/${options.site ? '' : 'kinetra.html'}`;

const record_callbacks = () => {
  const request = window.requestAnimationFrame.bind(window);
  window.__frames = { seen: 0, times: [] };
  window.requestAnimationFrame = (callback) =>
    request((time) => {
      const start = performance.now();
      try {
        callback(time);
      } finally {
        window.__frames.seen += 1;
        window.__frames.times.push(performance.now() - start);
      }
    });
};

const browser = await chromium.launch({ args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });

async function measure(world, run) {
  const context = await browser.newContext({
    viewport: { width: 390, height: 844 },
    hasTouch: true,
    isMobile: true,
  });
  await context.addInitScript(record_callbacks);
  const page = await context.newPage();
  const errors = [];
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  page.on('pageerror', (error) => errors.push(error.message));
  const query = ['--seed', options.seed, ...world.args].map((arg) => `arg=${encodeURIComponent(arg)}`).join('&');
  await page.goto(`${base}?${query}`);
  const warm = 60;
  const deadline = Date.now() + 120000;
  while ((await page.evaluate(() => window.__frames.seen)) < warm) {
    if (errors.length > 0 || Date.now() > deadline)
      throw new Error(`${world.name} drew no ${warm} frames: ${errors.join('; ') || 'too slow'}`);
    await page.waitForTimeout(100);
  }
  if (world.out) {
    await page.mouse.move(195, 420);
    for (let notch = 0; notch < 20; ++notch) {
      await page.mouse.wheel(0, 200);
      await page.waitForTimeout(50);
    }
  }
  const protocol = await context.newCDPSession(page);
  await protocol.send('Emulation.setCPUThrottlingRate', { rate: slow });
  await page.waitForTimeout(1000);
  await page.evaluate(() => void (window.__frames.times = []));
  await page.waitForTimeout(seconds * 1000);
  const times = (await page.evaluate(() => window.__frames.times)).sort((a, b) => a - b);
  await protocol.send('Emulation.setCPUThrottlingRate', { rate: 1 });
  if (options.shots && run === 0)
    await page.screenshot({ path: join(options.shots, `${world.name.replaceAll(/\W+/g, '-')}.png`) });
  await context.close();
  if (errors.length > 0) throw new Error(`${world.name}: ${errors.join('; ')}`);
  const at = (share) => times[Math.min(times.length - 1, Math.floor(share * times.length))];
  return { median: at(0.5), high: at(0.95), longest: times.at(-1), rate: times.length / seconds };
}

const measured = [];
for (const world of worlds) {
  const taken = [];
  for (let run = 0; run < runs; ++run) {
    const result = await measure(world, run);
    taken.push(result);
    const shown = ['median', 'high', 'longest'].map((key) => `${key} ${result[key].toFixed(1)} ms`).join(', ');
    console.log(`${world.name}, run ${run + 1}: ${shown}, ${result.rate.toFixed(0)} frames a second`);
  }
  const middle = {};
  const cell = {};
  for (const key of ['median', 'high', 'longest', 'rate']) {
    const sorted = taken.map((result) => result[key]).sort((a, b) => a - b);
    const digits = key === 'rate' ? 0 : 1;
    middle[key] = sorted[Math.floor(sorted.length / 2)];
    cell[key] = `${middle[key].toFixed(digits)} (${sorted[0].toFixed(digits)} to ${sorted.at(-1).toFixed(digits)})`;
  }
  measured.push({ name: world.name, middle, cell });
}
await browser.close();
server.close();

const control = measured.find((world) => world.name === river)?.middle.high;
const table = [
  `### Evo's frame callback at 390 by 844, processor slowed ${slow} times`,
  '',
  `The middle of ${runs} runs of ${seconds} s, with the lowest and the highest run. A slowed processor is not a phone, ` +
    'and other work on the machine moves the numbers. Nothing depends on them.',
  '',
  '| World | Median, ms | 95th percentile, ms | Longest, ms | Frames a second | 95th against RIVER | Marks |',
  '| --- | --- | --- | --- | --- | --- | --- |',
  ...measured.map(({ name, middle, cell }) => {
    const against = control ? (middle.high / control).toFixed(2) : '';
    return `| ${name} | ${cell.median} | ${cell.high} | ${cell.longest} | ${cell.rate} | ${against} | ${verdict(middle)} |`;
  }),
  '',
  `Marks: pass at a median of ${marks.median.pass} ms and a 95th percentile of ${marks.high.pass} ms or less, ` +
    `fail above ${marks.median.fail} or ${marks.high.fail} ms.`,
  '',
].join('\n');
console.log(table);
for (const path of [options.out, process.env.GITHUB_STEP_SUMMARY].filter(Boolean)) await appendFile(path, table);
