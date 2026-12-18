// The browser storage check of Lab's web build (tools/web/README.md): serves the build folder
// and opens the page of the storage check (kinetra_lab_web_store_check.html, built by the `web`
// preset) in headless Chromium twice in one browser profile: first to write a document into
// the run's store, then, as a new load of the page, to read it back from localStorage. The
// second load also fills the storage until a write is refused, reports the room it measured,
// and removes what it wrote. A third load exports both entries as one bundle, which the browser
// downloads, and removes them; a fourth takes the bundle back through the page's file picker
// (IMPORT of #475, step 5) and must find both entries. A key of another script on the page must
// stay untouched. Then the scenes check (#919) opens its own page
// (kinetra_lab_web_scenes_check.html) in the same profile: a load takes a scene file of Demo through
// MY DATA's IMPORT, and a new load must find it listed under MY SCENES and running. Last, the
// same page plays a Dotio round to a NEW RECORD (`record`), and a new load must compare a shorter
// round with that record (`best`, #476).
//
//   node tools/web/web_store.mjs build-web     (from the repository's root, for Demo's example scene)
//
// Needs the `playwright` package and its Chromium. Writes a line to the file in
// $GITHUB_STEP_SUMMARY when that is set.
import { createServer } from 'node:http';
import { appendFile, readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const root = resolve(process.argv[2] ?? 'build-web');
const page_name = 'kinetra_lab_web_store_check.html';
const scenes_page = 'kinetra_lab_web_scenes_check.html';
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

const browser = await chromium.launch();
const context = await browser.newContext();
const page = await context.newPage();
const lines = [];
page.on('console', (message) => lines.push(message.text()));
page.on('pageerror', (error) => lines.push(`store check: FAIL page error: ${error.message}`));

// Loads the page with `step`, runs `then` on it, and waits for its last line: ok, FAIL, or the
// deadline.
// `check` names the page and its lines: `store` or `scenes`.
async function run(step, then = async () => {}, check = 'store') {
  lines.length = 0;
  await page.goto(`${origin}/${check === 'store' ? page_name : scenes_page}?arg=${step}`);
  await then();
  const deadline = Date.now() + 60000;
  const last = () => lines.find((line) => line === `${check} check: ok` || line.startsWith(`${check} check: FAIL`));
  while (!last() && Date.now() < deadline) await page.waitForTimeout(100);
  for (const line of lines.filter((line) => line.startsWith(`${check} check:`))) console.log(`  ${line}`);
  return last() === `${check} check: ok`;
}

const foreign = ['other-app', 'theirs'];
await page.goto(`${origin}/`);
await page.evaluate(([key, value]) => localStorage.setItem(key, value), foreign);
const wrote = await run('write');
const read = wrote && (await run('read'));
// The read's room, before the next steps clear the lines.
const room = lines.find((line) => line.startsWith('store check: room'))?.replace('store check: ', '') ?? 'not measured';
// The export's download, then the same file through the picker: a click first, so the browser
// lets the page open its picker.
const downloaded = page.waitForEvent('download', { timeout: 60000 }).catch(() => null);
const exported = read && (await run('export'));
const download = exported ? await downloaded : null;
const bundle = download ? await download.path() : null;
const named = download?.suggestedFilename() === 'kinetra-lab-data.json';
const format = bundle ? JSON.parse(await readFile(bundle, 'utf8')).format : null;
page.once('filechooser', (chooser) => chooser.setFiles(bundle));
const imported = named && format === 'kinetra-lab.export' &&
  (await run('import', async () => {
    await page.mouse.click(5, 5);
    await page.evaluate(() => { globalThis.kinetraLabChoose = true; });
  }));
// A scene file of Demo, named as the scenes page expects, through IMPORT; then a new load lists it.
const scene = JSON.parse(await readFile(resolve('labs/demo/tests/data/two-groups.json'), 'utf8'));
scene.name = 'Web Import';
page.once('filechooser', (chooser) => chooser.setFiles({
  name: 'web-import.json', mimeType: 'application/json', buffer: Buffer.from(JSON.stringify(scene)),
}));
const scene_imported = await run('import', async () => {
  await page.mouse.click(5, 5);
  await page.evaluate(() => { globalThis.kinetraLabChoose = true; });
}, 'scenes');
const scene_listed = scene_imported && (await run('list', async () => {}, 'scenes'));
const record_kept = (await run('record', async () => {}, 'scenes')) && (await run('best', async () => {}, 'scenes'));
const kept = (await page.evaluate((key) => localStorage.getItem(key), foreign[0])) === foreign[1];
const left = await page.evaluate(() => Object.keys(localStorage).filter((key) => key.startsWith('kinetra-lab/')));
const ok = wrote && read && imported && scene_listed && record_kept && kept && left.length === 0;
console.log(`${ok ? 'PASS' : 'FAIL'} web store: written, read back after a reload, ${room}` +
  `${imported ? ', exported and imported' : `; export and import failed (download ${download ? 'made' : 'missing'}, ` +
    `file ${named ? 'named kinetra-lab-data.json' : 'misnamed'}, format ${format})`}` +
  `${scene_listed ? ', a scene imported, listed after a reload and run' : `; the scene was ${scene_imported ? 'imported but not listed or not run' : 'not imported'}`}` +
  `${record_kept ? ", Dotio's record kept across a reload" : "; Dotio's record was not kept across a reload"}` +
  `${kept ? '' : '; another key was changed'}${left.length === 0 ? '' : `; left behind: ${left.join(', ')}`}`);

await browser.close();
server.close();
if (process.env.GITHUB_STEP_SUMMARY)
  await appendFile(process.env.GITHUB_STEP_SUMMARY, `\nWeb store check: ${ok ? 'pass' : 'FAIL'}, ${room}; scenes ${scene_listed ? 'listed and run' : 'FAIL'}; record ${record_kept ? 'kept' : 'FAIL'}.\n`);
process.exit(ok ? 0 : 1);
