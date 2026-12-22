import { ESPLoader, Transport } from "./vendor/esptool-0.7.1.js";

const consent = document.querySelector("#consent");
const install = document.querySelector("#install");
const progress = document.querySelector("#progress");
const status = document.querySelector("#status");
const supported = window.isSecureContext && !!navigator.serial;
let busy = false;
const update = () => { install.disabled = busy || !consent.checked || !supported; };
consent.addEventListener("change", update);
status.textContent = supported ? "" : "请用电脑端 Chrome 或 Edge 通过 HTTPS 打开本页。";
update();

function hex(bytes) {
  return Array.from(new Uint8Array(bytes), byte => byte.toString(16).padStart(2, "0")).join("");
}
async function fetchOK(path) {
  const r = await fetch(path, { cache: "no-store" });
  if (!r.ok) throw new Error("无法读取 " + path);
  return r;
}
async function loadFirmware() {
  const manifest = await (await fetchOK("manifest.json")).json();
  const build = manifest.builds.find(b => b.chipFamily === "ESP32-S3");
  return Promise.all(build.parts.map(async part => {
    const data = new Uint8Array(await (await fetchOK(part.path)).arrayBuffer());
    if (data.length !== part.size || hex(await crypto.subtle.digest("SHA-256", data)) !== part.sha256) {
      throw new Error("固件下载校验失败，请刷新后重试。");
    }
    return { ...part, data };
  }));
}
install.addEventListener("click", async () => {
  if (install.disabled) return;
  busy = true;
  consent.disabled = true;
  update();
  let transport, loader, written = false, detected = false;
  progress.value = 0;
  progress.hidden = true;
  try {
    const port = await navigator.serial.requestPort();
    status.textContent = "正在读取并校验固件…";
    const parts = await loadFirmware();
    transport = new Transport(port);
    loader = new ESPLoader({ transport, baudrate: 115200, romBaudrate: 115200 });
    status.textContent = "正在识别芯片和闪存…";
    await loader.detectChip();
    detected = true;
    if (loader.chip.CHIP_NAME !== "ESP32-S3") throw new Error("芯片与 ESP32-S3 固件不匹配。");
    if (loader.secureDownloadMode) throw new Error("此板启用了安全下载模式。");
    const security = await loader.getSecurityInfo();
    const cryptBits = security.flashCryptCnt.toString(2).replaceAll("0", "").length;
    if (security.parsedFlags.SECURE_BOOT_EN || cryptBits % 2) {
      throw new Error("此板启用了安全启动或闪存加密。");
    }
    loader.ESP_RAM_BLOCK = 256;
    await loader.runStub();
    loader.FLASH_WRITE_SIZE = 256;
    if (await loader.detectFlashSize() !== "16MB") throw new Error("此版本需要 16 MB 闪存。");
    const total = parts.reduce((sum, p) => sum + p.size, 0);
    let complete = 0;
    progress.hidden = false;
    for (const part of parts) {
      status.textContent = "正在写入并回读校验，请保持 USB 连接…";
      await loader.writeFlash({
        fileArray: [{ address: part.offset, data: part.data }],
        flashMode: "keep", flashFreq: "keep", flashSize: "keep", eraseAll: false, compress: true,
        calculateMD5Hash: () => part.md5,
        reportProgress: (_index, sent, size) => { progress.value = 100 * (complete + part.size * Math.min(1, sent / size)) / total; }
      });
      complete += part.size;
    }
    written = true;
    progress.value = 100;
    status.textContent = "烧录和校验完成。板子重新启动后会显示圣诞树。";
  } catch (error) {
    status.textContent = error.name === "NotFoundError" ? "已取消选择设备。" : "烧录未完成。" + error.message + " 请检查连接后重试。";
  } finally {
    if (detected) {
      try { await loader.after("hard_reset"); }
      catch { if (written) status.textContent = "固件已写入并通过校验。请重新插拔 USB 启动板子。"; }
    }
    try { await transport?.disconnect(); } catch { /* The port may disappear during reset. */ }
    busy = false;
    consent.disabled = false;
    update();
  }
});
