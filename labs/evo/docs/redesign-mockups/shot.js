const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 1600, height: 900 }, deviceScaleFactor: 1 });
  p.on('pageerror', e => console.log('ERR', e.message));
  for (const s of process.argv.slice(3)) {
    await p.goto('file://' + __dirname + '/evo.html?scene=' + s);
    await p.waitForFunction(() => document.title === 'done', null, { timeout: 5000 }).catch(() => console.log('timeout', s));
    await p.screenshot({ path: process.argv[2] + '/' + s + '.png' });
  }
  await b.close();
})();
