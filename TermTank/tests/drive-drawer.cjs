const assert = require('node:assert/strict');
const { mkdir, writeFile } = require('node:fs/promises');
const path = require('node:path');

const boards = [
  { name: 'AMOLED-2.16', size: [480, 480], close: [422, 48], upper: [240, 141], outside: [3, 240] },
  { name: 'AMOLED-1.75C', size: [466, 466], close: [233, 400], upper: [233, 130], outside: [8, 233] },
  { name: 'LCD-3.49', size: [640, 172], close: [600, 24], upper: [320, 27] },
];

async function drive(url, output) {
  const base = new URL(url);
  assert.equal(base.hostname, '127.0.0.1', 'Use a disposable loopback simulator.');
  await mkdir(output, { recursive: true });
  let browser;
  const pageErrors = [];
  const actions = [];
  const report = { url: base.href, actions, pageErrors };
  try {
    const { chromium } = require(process.env.TERMTANK_PLAYWRIGHT_MODULE || 'playwright');
    const channel = process.env.TERMTANK_CHROME_CHANNEL;
    browser = await chromium.launch(channel ? { channel } : {});
    const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
    page.on('pageerror', error => pageErrors.push(error.message));
    page.setDefaultTimeout(8000);
    const fb = page.locator('#fb');
    const responseFrom = (response, endpoint) =>
      response.url() === new URL(endpoint, base).href && response.request().method() === 'POST';

    function readFrame(response, boardId) {
      assert.equal(response.status(), 200);
      const headers = response.headers();
      const meta = JSON.parse(headers['x-sim-meta']);
      assert.equal(meta.board_type, boardId);
      assert.deepEqual([meta.width, meta.height], boards[boardId].size);
      assert.equal(Number(headers['content-length']), meta.width * meta.height * 2);
      return meta;
    }

    const [initial] = await Promise.all([
      page.waitForResponse(response => responseFrom(response, '/api/board')),
      page.goto(base.href),
    ]);
    readFrame(initial, 0);
    await page.waitForFunction(() => /^\d+$/.test(document.querySelector('#t-fps').textContent));
    await page.locator('[data-scale="1x"]').click();
    await fb.scrollIntoViewIfNeeded();

    for (const [boardId, board] of boards.entries()) {
      const [selected] = await Promise.all([
        page.waitForResponse(response => responseFrom(response, '/api/board') &&
          response.request().postDataJSON().board === boardId),
        page.locator('#board-tabs [data-board="' + boardId + '"]').click(),
      ]);
      const baseline = readFrame(selected, boardId);
      const bottom = [
        baseline.hot_x + Math.floor(baseline.hot_w / 2),
        baseline.hot_y + Math.floor(baseline.hot_h / 2),
      ];
      assert.ok(baseline.hot_w > 0 && baseline.hot_h > 0 && bottom[1] > 40);
      const center = board.size.map(size => size / 2);

      async function point([x, y]) {
        const box = await fb.boundingBox();
        return [box.x + x * box.width / board.size[0],
          box.y + y * box.height / board.size[1]];
      }

      async function press(at) {
        await page.mouse.move(...await point(at));
        await Promise.all([
          page.waitForRequest(request => request.url() === new URL('/api/tick', base).href &&
            request.postDataJSON().pressed === 1 &&
            Math.abs(request.postDataJSON().x - at[0]) <= 1 &&
            Math.abs(request.postDataJSON().y - at[1]) <= 1),
          page.mouse.down(),
        ]);
      }

      async function tap(at) {
        await press(at);
        await page.mouse.up();
      }

      async function swipe(from, to) {
        await press(from);
        await page.mouse.move(...await point(to), { steps: 8 });
        await page.mouse.up();
      }

      async function check(action, expected, coordinates) {
        const entry = { board: board.name, action, coordinates, expectedMenuOpen: expected };
        actions.push(entry);
        try {
          await page.waitForFunction(text => document.querySelector('#act-menu').textContent === text,
            expected ? '关闭触控菜单' : '打开触控菜单');
          const response = await page.waitForResponse(frame => responseFrom(frame, '/api/tick'));
          entry.meta = readFrame(response, boardId);
          entry.boardLabel = await page.locator('#board-label').textContent();
          entry.menuLabel = await page.locator('#act-menu').textContent();
          assert.equal(entry.meta.menu_open, expected);
          assert.equal(entry.meta.prism_enabled, 0);
          assert.ok(entry.boardLabel.endsWith(board.size.join('×')));
        } finally {
          entry.screenshot = board.name + '-' + action + '.png';
          await page.screenshot({ path: path.join(output, entry.screenshot) });
        }
      }

      await check('cold-start', 0, []);
      await tap(bottom);
      await check('tap-hotspot', 1, [bottom]);
      await tap(board.close);
      await check('tap-close', 0, [board.close]);
      const swipeEnd = [bottom[0], bottom[1] - 40];
      await swipe(bottom, swipeEnd);
      await check('swipe-up', 1, [bottom, swipeEnd]);
      const closeEnd = [board.upper[0], board.upper[1] + 65];
      await swipe(board.upper, closeEnd);
      await check('swipe-down', 0, [board.upper, closeEnd]);
      await press(center);
      await check('hold-until-open', 1, [center]);
      await page.mouse.up();
      if (board.outside) {
        await tap(board.outside);
        await check('tap-outside', 0, [board.outside]);
      } else {
        await tap(board.close);
        await check('tap-close-after-hold', 0, [board.close]);
      }
    }
    assert.deepEqual(pageErrors, []);
    report.passed = true;
    console.log('Verified touch drawer on all three boards.');
  } catch (error) {
    report.error = error.message;
    throw error;
  } finally {
    try {
      await browser?.close();
    } finally {
      await writeFile(path.join(output, 'drawer.json'), JSON.stringify(report, null, 2) + '\n');
    }
  }
}

const [url, output] = process.argv.slice(2);
if (!url || !output) {
  console.error('Usage: node drive-drawer.cjs http://127.0.0.1:18776/ <evidence-directory>');
  process.exitCode = 2;
} else {
  drive(url, output).catch(error => {
    console.error(error);
    process.exitCode = 1;
  });
}
