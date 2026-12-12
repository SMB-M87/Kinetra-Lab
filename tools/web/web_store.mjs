// The browser storage check of Lab's web build (tools/web/README.md): serves the build folder
// and opens the page of the storage check (kinetra_lab_web_store_check.html, built by the `web`
// preset) in headless Chromium twice in one browser profile: first to write a document into
// the run's store, then, as a new load of the page, to read it back from localStorage. The
// second load also fills the storage until a write is refused, reports the room it measured,
// and removes what it wrote. A key of another script on the page must stay untouched.
//
//   node tools/web/web_store.mjs build-web
//
// Needs the `playwright` package and its Chromium. Writes a line to the file in
// $GITHUB_STEP_SUMMARY when that is set.
import { createServer } from 'node:http';
import { appendFile, readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const root = resolve(process.argv[2] ?? 'build-web');
const page_name = 'kinetra_lab_web_store_check.html';
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = createServer(async (request, response) => {
  // An empty page of the same origin, to set a key before the check's page runs.
  if (request.url === '/') {
    response.writeHead(200, { 'Content-Type': 'text/html' }).end('<!doctype html><title>blank</title>');
    return;
  }
  const path = join(root, decodeURIComponent(new URL(request.url, 'http://x').pathname));
  // Only files inside the served directory.
  if (!path.startsWith(root + sep)) {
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
const origin = `http://127.0.0.1:${server.address().port}`;
const base = `${origin}/${page_name}`;

const browser = await chromium.launch();
const context = await browser.newContext();
const page = await context.newPage();
const lines = [];
page.on('console', (message) => lines.push(message.text()));
page.on('pageerror', (error) => lines.push(`store check: FAIL page error: ${error.message}`));

// Loads the page with `step` and waits for its last line: ok, FAIL, or the deadline.
async function run(step) {
  lines.length = 0;
  await page.goto(`${base}?arg=${step}`);
  const deadline = Date.now() + 60000;
  const last = () => lines.find((line) => line === 'store check: ok' || line.startsWith('store check: FAIL'));
  while (!last() && Date.now() < deadline) await page.waitForTimeout(100);
  for (const line of lines.filter((line) => line.startsWith('store check:'))) console.log(`  ${line}`);
  return last() === 'store check: ok';
}

const foreign = ['other-app', 'theirs'];
await page.goto(`${origin}/`);
await page.evaluate(([key, value]) => localStorage.setItem(key, value), foreign);
const wrote = await run('write');
const read = wrote && (await run('read'));
const kept = (await page.evaluate((key) => localStorage.getItem(key), foreign[0])) === foreign[1];
const left = await page.evaluate(() => Object.keys(localStorage).filter((key) => key.startsWith('kinetra-lab/')));
const ok = wrote && read && kept && left.length === 0;
const room = lines.find((line) => line.startsWith('store check: room'))?.replace('store check: ', '') ?? 'not measured';
console.log(`${ok ? 'PASS' : 'FAIL'} web store: written, read back after a reload, ${room}` +
  `${kept ? '' : '; another key was changed'}${left.length === 0 ? '' : `; left behind: ${left.join(', ')}`}`);

await browser.close();
server.close();
if (process.env.GITHUB_STEP_SUMMARY)
  await appendFile(process.env.GITHUB_STEP_SUMMARY, `\nWeb store check: ${ok ? 'pass' : 'FAIL'}, ${room}.\n`);
process.exit(ok ? 0 : 1);
