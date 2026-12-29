// Drives the HOST_RENDER page in a real browser. usage: node browser_test.js <url> <token-file> <shot.png> [seconds]
const { chromium } = require('playwright'), fs = require('fs');
(async () => {
  const [url, tf, shot, secs] = process.argv.slice(2);
  const b = await chromium.launch(), c = await b.newContext({ ignoreHTTPSErrors: true, viewport: { width: 1280, height: 720 } }), p = await c.newPage();
  p.on('console', m => console.log('console:', m.text())); p.on('pageerror', e => console.log('pageerror:', e.message));
  await p.goto(url);
  const h264 = await p.evaluate(async () => 'VideoDecoder' in window ? (await VideoDecoder.isConfigSupported({ codec: 'avc1.42C01F' })).supported : 'no WebCodecs');
  console.log('H.264 decoding in this browser:', h264);
  await p.fill('#tok', 'wrong'); await p.click('button'); await p.waitForFunction(() => document.getElementById('msg').textContent); console.log('wrong token ->', await p.textContent('#msg'));
  await p.fill('#tok', fs.readFileSync(tf, 'utf8').trim()); await p.click('button'); await p.waitForTimeout(2500);
  await p.keyboard.press('Space'); await p.waitForTimeout(300); await p.keyboard.down('KeyW'); await p.waitForTimeout(230); await p.keyboard.up("KeyW"); await p.waitForTimeout((secs || 3) * 1000);
  console.log('stats', JSON.stringify(await p.evaluate(() => window.fpvStats || null)), 'message:', await p.textContent('#msg'));
  await p.screenshot({ path: shot }); await b.close();
})().catch(e => { console.error(e.message); process.exit(1); });
