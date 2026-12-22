const assert = require('node:assert/strict');
const { mkdir } = require('node:fs/promises');
const path = require('node:path');

async function main() {
  const [url, output] = process.argv.slice(2);
  const token = process.env.TERMTANK_FEATURE_VISIBILITY_TOKEN;
  assert.ok(token);
  const base = new URL(url);
  assert.equal(base.hostname, '127.0.0.1');
  const { chromium } = require(process.env.TERMTANK_PLAYWRIGHT_MODULE || 'playwright');
  const channel = process.env.TERMTANK_CHROME_CHANNEL;
  const browser = await chromium.launch(channel ? { channel } : {});
  try {
    const page = await browser.newPage({ viewport: { width: 390, height: 900 } });
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    await page.addInitScript(value => localStorage.setItem('termtank.console.token', value), token);
    await page.goto(base.href);
    await page.locator('#tap').waitFor({ state: 'visible' });
    await page.locator('[data-tab="system"]').click();
    await page.locator('#clock_enabled').waitFor({ state: 'visible' });
    for (const selector of [
      '#brightness', '#prism_enabled', '#prism_mirror_h', '#prism_mirror_v',
      '#prism_viewport_scale', '#prism-hint', '#sonar_visible',
    ]) {
      assert.equal(await page.locator(selector).count(), 1);
      assert.equal(await page.locator(selector).isVisible(), false, selector);
    }
    assert.equal(await page.getByText(/顶敲|敲击顶部/).count(), 0);
    assert.deepEqual(errors, []);
    await mkdir(output, { recursive: true });
    await page.screenshot({ path: path.join(output, 'console-without-hardware-controls.png'), fullPage: true });
    console.log('Browser: unavailable optical, brightness and top-knock controls hidden');
  } finally {
    await browser.close();
  }
}

main().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
