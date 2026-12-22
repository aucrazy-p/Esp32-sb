const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const {chromium} = require(process.env.TERMTANK_PLAYWRIGHT_MODULE || 'playwright');
const [origin, output] = process.argv.slice(2);

async function verify() {
  const channel = process.env.TERMTANK_CHROME_CHANNEL;
  const browser = await chromium.launch(channel ? {channel} : {});
  const page = await browser.newPage({locale:'zh-CN',viewport:{width:390,height:740}, isMobile:true, hasTouch:true});

  const errors = [];
  const states = [];
  page.on('pageerror', error => errors.push(error.message));
  const wait = (id, state = 'visible') => page.locator(id).waitFor({state, timeout:12000});
  const capture = async (state, id) => {
    await wait(id);
    await page.screenshot({path:path.join(output, 'phone-' + state + '.png'), fullPage:true});
    states.push(state);
  };
  async function meta(pathname, data) {
    const response = await page.request.post(origin + pathname, {data});
    assert.ok(response.ok());
    return JSON.parse(response.headers()['x-sim-meta']);
  }
  async function action(name) {
    return meta('api/action', {action:name});
  }
  async function tap(x, y) {
    await meta('api/tick', {pressed:1,x,y});
    return meta('api/tick', {pressed:0,x,y});
  }
  async function openPhone() {
    const state = await meta('api/tick', {});
    await tap(state.hot_x + state.hot_w / 2, state.hot_y + state.hot_h / 2);
    await tap(314,50);
    await tap(240,321);
    await tap(357,444);
    const updated = await meta('api/tick', {});
    assert.equal(updated.prov_state, 2);
    assert.equal(updated.console_online, false);
  }
  try {
    await page.goto(origin + 'provision/');
    await page.getByRole('button', {name:/ChinaNet-7A2F/}).waitFor();
    await capture('networks', '#networks');
    assert.equal(await page.locator('.row').count(), 16);
    assert.equal(await page.getByText('Legacy-WEP').count(), 0);
    assert.equal(await page.getByText('Office-IoT',{exact:true}).count(), 1);
    assert.equal(await page.getByText('Studio',{exact:true}).count(), 0);
    await page.locator('#refresh').click();
    await page.waitForFunction(() => document.querySelector('#refresh').disabled);
    await page.waitForFunction(() => !document.querySelector('#refresh').disabled);

    await page.getByRole('button', {name:/ChinaNet-7A2F/}).click();
    await wait('#credential');
    await page.locator('#password').fill('1234567');
    assert.equal(await page.locator('#connect').isDisabled(), true);
    await page.locator('#password').fill('wrongpass');
    await page.locator('#reveal').click();
    assert.equal(await page.locator('#password').getAttribute('type'), 'text');
    await page.locator('#reveal').click();
    await capture('credential', '#credential');
    await page.locator('#connect').click();
    await capture('connecting', '#connecting');
    await wait('#form-error');
    await capture('credential-error', '#credential');
    assert.equal(await page.locator('#password').inputValue(), 'wrongpass');
    assert.match(await page.locator('#form-error').textContent(), /密码错误/);

    await page.locator('.back').click();
    await page.locator('#manual').click();
    await page.locator('#ssid').fill('5g');
    await page.locator('#connect').click();
    await wait('#connecting');
    await wait('#list-error');
    assert.match(await page.locator('#list-error').textContent(), /2.4 GHz/);

    await page.getByRole('button', {name:/Cafe_Guest/}).click();
    await wait('#connecting');
    await page.locator('#cancel').click();
    await wait('#networks');
    const afterCancel = await meta('api/tick',{});
    assert.equal(afterCancel.prov_busy,1);

    await action('menu');
    await page.locator('#offline').waitFor({timeout:37000});
    await capture('offline', '#offline');
    assert.equal(await page.locator('#views').evaluate(node => node.inert), true);
    await openPhone();
    await wait('#offline','hidden');
    await wait('#networks');
    await page.getByRole('button',{name:/Cafe_Guest/}).click();
    await wait('#connected');
    await capture('connected', '#connected');
    assert.equal(await page.locator('#host-address').textContent(),'termtank.local');
    assert.equal(await page.locator('#connected-ssid').textContent(),'Cafe_Guest');
    await page.locator('#copy').click();
    assert.ok(await page.locator('#copy').textContent() === '已复制' ||
              await page.evaluate(() => window.getSelection().toString()) === 'termtank.local');
    await page.locator('#finish').click();
    await page.waitForFunction(async () => {
      const response = await fetch('/api/prov/status');
      return response.status === 503;
    });
    const final = await meta('api/tick', {});
    assert.equal(final.network_ssid, 'Cafe_Guest');
    assert.ok(final.console_online);
    assert.deepEqual(errors, []);
    fs.writeFileSync(path.join(output,'phone.json'), JSON.stringify({states, errors, final}, null, 2));
  } finally {
    await browser.close();
  }
}

verify().then(() => console.log('Phone provisioning states, retry, cancel, reconnect, copy, finish and console restoration passed'), error => {
  console.error(error);
  process.exitCode = 1;
});
