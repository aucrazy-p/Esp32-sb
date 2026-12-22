const assert = require('node:assert/strict');
const { mkdir, writeFile } = require('node:fs/promises');
const path = require('node:path');

async function readMeta(page, base) {
  const response = await page.request.post(new URL('/api/tick', base).href, { data: {} });
  assert.equal(response.status(), 200);
  return JSON.parse(response.headers()['x-sim-meta']);
}

const previewSide = 240;
const samplePoints = [[40, 40], [120, 120], [200, 200]];

function decodePreview(payload) {
  const output = new Uint16Array(previewSide * previewSide);
  let read = 0;
  let written = 0;
  while (read < payload.length) {
    const token = payload.readUInt16LE(read);
    read += 2;
    const count = (token & 0x7fff) + 1;
    if (token & 0x8000) {
      output.fill(payload.readUInt16LE(read), written, written + count);
      read += 2;
    } else {
      for (let i = 0; i < count; i++) output[written + i] = payload.readUInt16LE(read + i * 2);
      read += count * 2;
    }
    written += count;
  }
  assert.equal(written, output.length);
  assert.equal(read, payload.length);
  return output;
}

function trackPreview(page, base) {
  const frames = new Map();
  page.on('websocket', socket => {
    assert.equal(new URL(socket.url()).pathname, new URL('api/preview', base).pathname);
    let seq;
    socket.on('framereceived', ({ payload }) => {
      if (typeof payload === 'string') {
        ({ seq } = JSON.parse(payload));
      } else if (seq !== undefined) {
        const pixels = decodePreview(payload);
        frames.set(seq, samplePoints.map(([x, y]) => {
          const word = pixels[y * previewSide + x];
          return [word >> 11, (word >> 5) & 63, word & 31].map((value, channel) =>
            channel === 1 ? (value << 2) | (value >> 4) : (value << 3) | (value >> 2)).concat(255);
        }));
        if (frames.size > 8) frames.delete(frames.keys().next().value);
        seq = undefined;
      }
    });
  });
  return frames;
}

async function checkPreview(page, meta, frames) {
  const { width, height } = meta;
  const prism = Boolean(meta.prism_enabled);
  const scale = prism ? meta.prism_viewport_scale : 100;
  const crop = prism && meta.board_type === 2;
  const viewWidth = Math.floor((crop ? Math.min(width, height) : width) * scale / 100);
  const viewHeight = Math.floor((crop ? Math.min(width, height) : height) * scale / 100);
  const expected = {
    rect: [
      Math.floor((width - viewWidth) / 2) * 100 / width,
      Math.floor((height - viewHeight) / 2) * 100 / height,
      viewWidth * 100 / width,
      viewHeight * 100 / height,
    ],
    horizontal: prism && meta.prism_mirror_h ? -1 : 1,
    vertical: prism && meta.prism_mirror_v ? -1 : 1,
    samplePoints,
    side: previewSide,
  };
  const observation = await page.waitForFunction(expected => {
    const canvas = document.getElementById('preview-frame');
    if (canvas.hidden || canvas.width !== expected.side || canvas.height !== expected.side) return undefined;
    const rect = ['left', 'top', 'width', 'height'].map(property => parseFloat(canvas.style[property]));
    const transform = new DOMMatrix(getComputedStyle(canvas).transform);
    if (!rect.every((value, i) => Math.abs(value - expected.rect[i]) < .01) ||
        transform.a !== expected.horizontal || transform.d !== expected.vertical) return undefined;
    const context = canvas.getContext('2d');
    return {
      seq: Number(canvas.dataset.sequence),
      pixels: expected.samplePoints.map(([x, y]) => Array.from(context.getImageData(x, y, 1, 1).data)),
    };
  }, expected);
  const { seq, pixels } = await observation.jsonValue();
  assert.ok(await page.locator('#preview-state[data-live="true"]').isVisible());
  assert.deepEqual(pixels, frames.get(seq), 'Canvas pixels should match their RGB565 words.');
  return seq;
}

async function assertPreviewStops(base) {
  const count = async () => {
    const response = await fetch(new URL('/api/tick', base), { method: 'POST', body: '{}' });
    assert.equal(response.status, 200);
    await response.arrayBuffer();
    return Number(JSON.parse(response.headers.get('x-sim-meta')).preview_frames);
  };
  const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
  await wait(550);
  const stopped = await count();
  await wait(1750);
  assert.equal(await count(), stopped, 'Frame capture should stop without an active preview.');
}

async function drive(url, output) {
  const base = new URL(url);
  assert.equal(base.hostname, '127.0.0.1', 'Use a disposable loopback simulator.');
  await mkdir(output, { recursive: true });
  const { chromium } = require(process.env.TERMTANK_PLAYWRIGHT_MODULE || 'playwright');
  const channel = process.env.TERMTANK_CHROME_CHANNEL;
  const browser = await chromium.launch(channel ? { channel } : {});
  const actions = [];
  try {
    for (const width of [390, 1280]) {
      const page = await browser.newPage({ locale: 'zh-CN', viewport: { width, height: 900 } });
      const frames = trackPreview(page, base);
      const errors = [];
      page.on('pageerror', error => errors.push(error.message));
      page.setDefaultTimeout(15000);
      const locate = selector => page.locator(selector);
      const screenshot = async name => {
        assert.equal(await page.evaluate(() => document.documentElement.scrollWidth), width);
        await page.screenshot({ path: path.join(output, width + '-' + name + '.png'), fullPage: true });
      };
      const change = async (key, value, action, shown) => {
        const [response] = await Promise.all([
          page.waitForResponse(response => response.url() === new URL('api/settings', base).href &&
            response.request().method() === 'POST'),
          action(),
        ]);
        assert.equal(response.status(), 200, await response.text());
        await shown();
        const meta = await readMeta(page, base);
        assert.equal(Number(meta[key]), Number(value), key);
        actions.push({ width, action: key, value });
        return meta;
      };

      await page.goto(base.href, { waitUntil: 'domcontentloaded' });
      await locate('#pairing').waitFor();
      await screenshot('pairing');
      await locate('#pair-start').click();
      const boxes = locate('#pair-digits input');
      await boxes.first().waitFor();
      const requested = await readMeta(page, base);
      assert.ok(Number.isInteger(requested.pair_code) && requested.pair_code >= 0 && requested.pair_code <= 9999);
      const wrong = String((requested.pair_code + 1) % 10000).padStart(4, '0');
      for (let i = 0; i < 3; ++i) await boxes.nth(i).fill(wrong[i]);
      assert.match(await locate('#pair-time').textContent(), /\d+ 秒后失效/);
      await screenshot('pairing-code');
      await boxes.nth(3).fill(wrong[3]);
      await locate('#pair-error').filter({ hasText: '配对码无效' }).waitFor();
      assert.equal(await locate('#pair-digits[data-error]').count(), 1);
      await screenshot('pairing-error');

      await locate('#pair-start').click();
      await boxes.first().waitFor({ state: 'visible' });
      assert.equal((await readMeta(page, base)).pair_code, requested.pair_code);
      const firstSnapshot = page.waitForResponse(response => response.url() === new URL('api/status', base).href &&
        response.status() === 200);
      const correct = String(requested.pair_code).padStart(4, '0');
      for (let i = 0; i < 4; ++i) await boxes.nth(i).fill(correct[i]);
      const firstStatus = await (await firstSnapshot).json();
      await locate('#version').filter({ hasText: /\d/ }).waitFor();
      const initial = await readMeta(page, base);
      assert.equal(initial.pair_code, -1);
      await locate('#points').filter({ hasText: '✦ ' + firstStatus.points }).waitFor();
      assert.match(await locate('#capacity').textContent(), /^缸容 \d/);
      assert.equal(await locate('#pairing').isVisible(), false);
      actions.push({ width, action: 'pair' });
      const previewToggle = locate('#preview-toggle');
      assert.equal(await previewToggle.getAttribute('aria-expanded'), 'false');
      assert.equal(await locate('#preview-screen').isVisible(), false);
      await assertPreviewStops(base);
      assert.equal(frames.size, 0, 'Pairing should not start a preview.');
      await previewToggle.click();
      assert.equal(await previewToggle.getAttribute('aria-expanded'), 'true');
      await checkPreview(page, initial, frames);

      await locate('[data-tab="scape"]').click();
      const theme = initial.theme === 2 ? 0 : 2;
      await change('theme', theme, () => locate('[data-theme="' + theme + '"]').click(),
        () => locate('[data-theme="' + theme + '"][aria-pressed="true"]').waitFor());
      await screenshot('theme');

      await locate('[data-tab="system"]').click();
      for (const key of ['prism_enabled', 'prism_mirror_h', 'prism_mirror_v']) {
        const value = !Boolean(initial[key]);
        const changed = await change(key, value, () => locate('#' + key).click(),
          () => locate('#' + key + '[aria-checked="' + value + '"]').waitFor());
        await checkPreview(page, changed, frames);
      }
      assert.equal(await locate('#brightness option').count(), initial.prism_enabled ? 4 : 3);

      const range = locate('#prism_viewport_scale');
      const previous = Number(await range.inputValue());
      const target = previous === 70 ? 100 : 70;
      await range.scrollIntoViewIfNeeded();
      const { x, y, width: barWidth, height: barHeight } = await range.boundingBox();
      const at = value => x + 8 + (barWidth - 16) * (value - 70) / 30;
      const scaled = await change('prism_viewport_scale', target, async () => {
        await page.mouse.move(at(previous), y + barHeight / 2);
        await page.mouse.down();
        await page.mouse.move(at(target), y + barHeight / 2, { steps: 10 });
        await page.mouse.up();
      }, () => locate('#scale-value').filter({ hasText: target + '%' }).waitFor());
      assert.equal(await range.inputValue(), String(target));
      const seq = await checkPreview(page, scaled, frames);
      actions.push({ width, action: 'preview', seq });
      await previewToggle.click();
      assert.equal(await previewToggle.getAttribute('aria-expanded'), 'false');
      assert.equal(await locate('#preview-screen').isVisible(), false);
      await assertPreviewStops(base);
      await screenshot('system');

      const simAction = async action => {
        const response = await page.request.post(new URL('/api/action', base).href, { data: { action } });
        assert.equal(response.status(), 200);
        return JSON.parse(response.headers()['x-sim-meta']);
      };
      assert.equal(await locate('#ssid').textContent(), 'Studio');
      assert.equal(await locate('#wifi-address').textContent(), '192.168.1.23');
      const disabled = await simAction('toggle_console');
      assert.ok(disabled.network_online && !disabled.console_online);
      await locate('#connection-banner').waitFor();
      assert.ok(await locate('#brightness').isDisabled());
      await screenshot('disconnected');
      assert.ok((await simAction('toggle_console')).console_online);
      await locate('#connection-banner').waitFor({ state: 'hidden' });
      assert.ok(await locate('#brightness').isEnabled());
      actions.push({ width, action: 'reconnect' });


      await locate('[data-tab="biology"]').click();
      const specimen = locate('[data-species="0"]');
      const count = Number((await specimen.locator('[data-count]').textContent()).split(' ')[1]);
      assert.ok(Number.isInteger(count));
      const interaction = async (endpoint, button, note) => {
        const snapshot = page.waitForResponse(response => response.url() === new URL('api/status', base).href &&
          response.status() === 200);
        const [response] = await Promise.all([
          page.waitForResponse(response => response.url() === new URL('api/' + endpoint, base).href &&
            response.request().method() === 'POST'),
          button.click(),
        ]);
        assert.equal(response.status(), 200, await response.text());
        await locate('#message').filter({ hasText: note }).waitFor();
        const status = await (await snapshot).json();
        await locate('#points').filter({ hasText: '✦ ' + status.points }).waitFor();
        return readMeta(page, base);
      };

      const beforeAdd = await readMeta(page, base);
      const added = await interaction('creatures/0/add', specimen.locator('[data-add]'), '已投放。');
      assert.equal(added.fish_count, beforeAdd.fish_count + 1);
      assert.ok(added.points >= beforeAdd.points, 'Adding the free species must not spend points.');
      assert.equal(await specimen.locator('[data-count]').textContent(), '缸内 ' + (count + 1));
      actions.push({ width, action: 'add', fish_count: added.fish_count });

      const released = await interaction('creatures/0/release', specimen.locator('[data-release]'), '已放生。');
      assert.equal(released.fish_count, beforeAdd.fish_count);
      assert.equal(released.points, beforeAdd.points);
      assert.equal(await specimen.locator('[data-count]').textContent(), '缸内 ' + count);
      actions.push({ width, action: 'release', fish_count: released.fish_count });
      await screenshot('specimens');

      const fed = await interaction('feed', locate('#feed'), '已投喂。');
      assert.ok(fed.food_count > released.food_count, 'Feed should add food particles.');
      actions.push({ width, action: 'feed', food_count: fed.food_count });

      const tapped = await interaction('tap', locate('#tap'), '已敲玻璃。');
      assert.ok(tapped.ripple_count > fed.ripple_count, 'Tap should create a ripple.');
      actions.push({ width, action: 'tap', ripple_count: tapped.ripple_count });

      await page.reload({ waitUntil: 'domcontentloaded' });
      await locate('#console').waitFor();
      assert.equal(await previewToggle.getAttribute('aria-expanded'), 'false');
      assert.equal(await locate('#pairing').isVisible(), false);
      assert.ok((await simAction('menu')).menu_open);
      for (const [x, y] of [[314, 50], [240, 321], [241, 224], [240, 430], [343, 345]]) {
        for (const pressed of [1, 0]) {
          const response = await page.request.post(new URL('/api/tick', base).href, { data: { x, y, pressed } });
          assert.equal(response.status(), 200);
        }
      }
      await locate('#pair-revoked').waitFor();
      await screenshot('pairing-revoked');
      assert.ok(!(await simAction('menu')).menu_open);
      assert.deepEqual(errors, []);
      await page.close();
      await assertPreviewStops(base);
    }
    await writeFile(path.join(output, 'console-tour.json'), JSON.stringify(actions, null, 2) + '\n');
  } finally {
    await browser.close();
  }
}

drive(process.argv[2], process.argv[3]).catch(error => {
  console.error(error);
  process.exitCode = 1;
});
