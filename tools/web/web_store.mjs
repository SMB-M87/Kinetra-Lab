import { createServer } from 'node:http';
import { appendFile, readFile } from 'node:fs/promises';
import { extname, join, resolve, sep } from 'node:path';
import { chromium } from 'playwright';

const root = resolve(process.argv[2] ?? 'build-web');
const page_name = 'kinetra_lab_web_store_check.html';
const scenes_page = 'kinetra_lab_web_scenes_check.html';
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = createServer(async (request, response) => {
  if (request.url === '/') {
    response.writeHead(200, { 'Content-Type': 'text/html' }).end('<!doctype html><title>blank</title>');
    return;
  }
  const path = join(root, decodeURIComponent(new URL(request.url, 'http://x').pathname));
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
await page.addInitScript(() => {
  globalThis.handedTypes = [];
  const create = URL.createObjectURL;
  URL.createObjectURL = (blob) => {
    globalThis.handedTypes.push(blob.type);
    return create.call(URL, blob);
  };
  globalThis.persistAsked = 0;
  globalThis.filesRead = 0;
  const read = Blob.prototype.arrayBuffer;
  Blob.prototype.arrayBuffer = function () {
    ++globalThis.filesRead;
    return answer === 'broken' ? Promise.reject(new Error('broken')) : read.call(this);
  };
  const [step, answer] = new URLSearchParams(location.search).getAll('arg');
  const persist = StorageManager.prototype.persist;
  const answers = new Map(Object.entries({
    kept: () => Promise.resolve(true),
    slow: () => new Promise((agree) => setTimeout(() => agree(true), 500)),
    refused: () => Promise.resolve(false),
    rejected: () => Promise.reject(new Error('rejected')),
    throws: () => { throw new Error('thrown'); },
    silent: () => new Promise(() => {}),
  }));
  StorageManager.prototype.persist = function () {
    ++globalThis.persistAsked;
    const answered = step === 'keeps' ? answers.get(answer) : undefined;
    return typeof answered === 'function' ? answered() : persist.call(this);
  };
  if (step === 'keeps' && answer === 'missing')
    Object.defineProperty(Navigator.prototype, 'storage', { get: () => undefined });
});
const lines = [];
page.on('console', (message) => lines.push(message.text()));
page.on('pageerror', (error) => lines.push(`store check: FAIL page error: ${error.message}`));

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
const room = lines.find((line) => line.startsWith('store check: room'))?.replace('store check: ', '') ?? 'not measured';
const downloaded = page.waitForEvent('download', { timeout: 60000 }).catch(() => null);
const exported = read && (await run('export'));
const download = exported ? await downloaded : null;
const bundle = download ? await download.path() : null;
const named = download?.suggestedFilename() === 'kinetra-lab-data.json';
const json_type = download !== null && (await page.evaluate(() => globalThis.handedTypes.join())) === 'application/json';
const format = bundle ? JSON.parse(await readFile(bundle, 'utf8')).format : null;
page.once('filechooser', (chooser) => chooser.setFiles(bundle));
const imported = named && json_type && format === 'kinetra-lab.export' &&
  (await run('import', async () => {
    await page.mouse.click(5, 5);
    await page.evaluate(() => { globalThis.kinetraLabChoose = true; });
  }));
const picture_downloaded = page.waitForEvent('download', { timeout: 60000 }).catch(() => null);
const picture = (await run('bytes')) ? await picture_downloaded : null;
const picture_path = picture ? await picture.path() : null;
const every_byte = Buffer.from(Array.from({ length: 256 }, (_, value) => value));
const bytes_kept = picture_path !== null && picture.suggestedFilename() === 'every-byte.gif' &&
  every_byte.equals(await readFile(picture_path)) &&
  (await page.evaluate(() => globalThis.handedTypes.join())) === 'image/gif';
const take_failures = [];
for (const [answer, size, reads] of [['bytes', 256, 1], ['empty', 0, 1], ['large', 257, 0], ['broken', 256, 1], ['cancel', 0, 0]]) {
  let accept = 'no picker';
  const buffer = Buffer.concat([every_byte, every_byte]).subarray(0, size);
  page.once('filechooser', async (chooser) => {
    accept = await chooser.element().getAttribute('accept');
    if (answer === 'cancel') await chooser.element().dispatchEvent('cancel');
    else await chooser.setFiles({ name: 'every byte ü.gif', mimeType: 'image/gif', buffer });
  });
  const passed = await run(`take&arg=${answer}`, async () => {
    await page.mouse.click(5, 5);
    await page.evaluate(() => { globalThis.kinetraLabChoose = true; });
  });
  const read = await page.evaluate(() => globalThis.filesRead);
  if (!passed || accept !== '.gif,image/gif' || read !== reads) take_failures.push(`${answer} (accept ${accept}, read ${read} times)`);
}
const taken_in = take_failures.length === 0;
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
const keep_failures = [];
for (const answer of ['kept', 'slow', 'refused', 'rejected', 'throws', 'silent', 'missing', 'real']) {
  const passed = await run(`keeps&arg=${answer}`, async () => {}, 'scenes');
  const asked = await page.evaluate(() => globalThis.persistAsked);
  if (!passed || asked !== (answer === 'missing' ? 0 : 1)) keep_failures.push(`${answer} (persist() asked ${asked} times)`);
}
const counted = await page.evaluate(async () => {
  const before = (await navigator.storage.estimate()).usage;
  localStorage.setItem('other-app-size', 'x'.repeat(1 << 20));
  const after = (await navigator.storage.estimate()).usage;
  localStorage.removeItem('other-app-size');
  return after - before;
});
console.log(`  navigator.storage.estimate() counts ${counted} of 1048576 bytes written to localStorage`);
const keeps_told = keep_failures.length === 0;
const kept = (await page.evaluate((key) => localStorage.getItem(key), foreign[0])) === foreign[1];
const left = await page.evaluate(() => Object.keys(localStorage).filter((key) => key.startsWith('kinetra-lab/')));
const ok = wrote && read && imported && bytes_kept && taken_in && scene_listed && record_kept && keeps_told && kept && left.length === 0;
console.log(`${ok ? 'PASS' : 'FAIL'} web store: written, read back after a reload, ${room}` +
  `${imported ? ', exported and imported' : `; export and import failed (download ${download ? 'made' : 'missing'}, ` +
    `file ${named ? 'named kinetra-lab-data.json' : 'misnamed'}, type ${json_type ? 'JSON' : 'wrong'}, format ${format})`}` +
  `${bytes_kept ? ', bytes handed out as a GIF' : '; a file of bytes did not arrive as handed out'}` +
  `${taken_in ? ', a file taken in with its bytes, name, limit and cancel' : `; taking a file in went wrong for ${take_failures.join(', ')}`}` +
  `${scene_listed ? ', a scene imported, listed after a reload and run' : `; the scene was ${scene_imported ? 'imported but not listed or not run' : 'not imported'}`}` +
  `${record_kept ? ", Dotio's record kept across a reload" : "; Dotio's record was not kept across a reload"}` +
  `${keeps_told ? ', persist() asked once per page and its answer shown' : `; persist() went wrong for ${keep_failures.join(', ')}`}` +
  `${kept ? '' : '; another key was changed'}${left.length === 0 ? '' : `; left behind: ${left.join(', ')}`}`);

await browser.close();
server.close();
if (process.env.GITHUB_STEP_SUMMARY)
  await appendFile(process.env.GITHUB_STEP_SUMMARY, `\nWeb store check: ${ok ? 'pass' : 'FAIL'}, ${room}; scenes ${scene_listed ? 'listed and run' : 'FAIL'}; record ${record_kept ? 'kept' : 'FAIL'}; a file ${taken_in ? 'taken in' : 'FAIL'}; persist() ${keeps_told ? 'asked once and told' : 'FAIL'}.\n`);
process.exit(ok ? 0 : 1);
