/*
 * Cyber Christmas Tree · 赛博圣诞树
 * 硬件：Waveshare ESP32-S3-Touch-LCD-1.54 (240x240 ST7789 + CST816 + QMI8658)
 * 框架：Arduino (ESP32 core 3.2.0) + GFX_Library_for_Arduino v1.6.0
 *
 * 玩法：
 *   - 轻点屏幕：在触点炸出霓虹烟花，树灯加速闪烁
 *   - 摇一摇板子：全树彩灯爆发 + 雪花乱舞 + 切换配色主题
 *   - BOOT 键(GPIO0)单击：切换配色主题
 *   - PLUS 键(GPIO4)单击：切换灯光模式（常亮 / 呼吸 / 暴走）
 *   - PWR 键(GPIO5)单击：熄屏 / 亮屏
 *
 * 二次开发：改文件顶部的「主题配色」「树形参数」「动画参数」即可。
 */

#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <math.h>

// ==================== 引脚定义（来自官方例程/原理图） ====================
#define LCD_DC    45
#define LCD_CS    21
#define LCD_SCK   38
#define LCD_MOSI  39
#define LCD_RST   40
#define LCD_BL    46

#define I2C_SDA   42
#define I2C_SCL   41
#define TP_RST    47
#define TP_INT    48

#define KEY_BOOT  0
#define KEY_PLUS  4
#define KEY_PWR   5

#define TFT_W     240
#define TFT_H     240

// ==================== 动画参数 ====================
#define TREE_TOP      30
#define TREE_BOTTOM   196
#define TREE_CX       120
#define TREE_HALF_W   86
#define TREE_LAYERS   5
#define NUM_LIGHTS    46
#define NUM_SNOW      55
#define NUM_SPARKS    90
#define FPS           30

// ==================== 主题配色（RGB888，绘制时转 RGB565） ====================
struct Theme {
  const char *name;
  uint8_t bg[3];       // 背景
  uint8_t treeA[3];    // 树枝主色
  uint8_t treeB[3];    // 树枝渐变色
  uint8_t star[3];     // 树顶星
  uint8_t trunk[3];    // 树干
  uint8_t lights[6][3];// 6 色彩灯
};
static const Theme THEMES[] = {
  {"CYBER NEON", {4, 8, 22},    {0, 230, 255}, {255, 0, 190}, {255, 235, 90}, {120, 80, 255},
   {{0,255,255},{255,0,190},{255,220,60},{80,255,140},{180,90,255},{255,110,60}}},
  {"CLASSIC",    {6, 10, 18},   {40, 230, 90}, {20, 170, 70}, {255, 225, 80}, {150, 90, 45},
   {{255,45,55},{255,220,70},{60,255,120},{80,190,255},{255,140,220},{255,255,255}}},
  {"ICE AURORA", {3, 12, 26},   {90, 210, 255},{130, 110, 255},{220,250,255},{90,140,220},
   {{120,230,255},{170,150,255},{100,255,220},{255,255,255},{80,180,255},{200,130,255}}},
};
#define THEME_COUNT (sizeof(THEMES)/sizeof(THEMES[0]))

// ==================== 全局对象 ====================
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI, -1);
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 0 /*rotation*/, true /*IPS*/, TFT_W, TFT_H);

static uint16_t *fb = NULL;          // RGB565 帧缓冲（放 PSRAM）
static volatile bool fbReady = false;

static int themeIdx = 0;
static int lightMode = 0;            // 0=常亮 1=呼吸 2=暴走
static bool screenOn = true;
static uint32_t t0 = 0;

// 彩灯
struct Light { float x, y; int color; float phase, speed; };
static Light lights[NUM_LIGHTS];
// 雪花
struct Snow { float x, y, vy, drift; int size; };
static Snow snow[NUM_SNOW];
// 烟花粒子
struct Spark { float x, y, vx, vy, life, maxLife; int color; };
static Spark sparks[NUM_SPARKS];
static int sparkHead = 0;

// 触控 / IMU 状态
static int touchX = -1, touchY = -1;
static bool touched = false;
static int16_t accX = 0, accY = 0, accZ = 0;
static bool imuAlive = false;
static uint32_t lastShakeMs = 0;
static uint32_t boostUntilMs = 0;    // 点击后的树灯加速期

// ==================== 颜色 / 绘制工具 ====================
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
}
static inline void putPixel(int x, int y, uint16_t c) {
  if (x >= 0 && x < TFT_W && y >= 0 && y < TFT_H) fb[y * TFT_W + x] = c;
}
// 加色混合：霓虹辉光的关键
static inline void addPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b) {
  if (x < 0 || x >= TFT_W || y < 0 || y >= TFT_H) return;
  uint16_t c = fb[y * TFT_W + x];
  int nr = ((c >> 11) & 0x1F) * 8 + r;
  int ng = ((c >> 5) & 0x3F) * 4 + g;
  int nb = (c & 0x1F) * 8 + b;
  if (nr > 255) nr = 255;
  if (ng > 255) ng = 255;
  if (nb > 255) nb = 255;
  fb[y * TFT_W + x] = rgb565(nr, ng, nb);
}
static void fillRect(int x, int y, int w, int h, uint16_t c) {
  for (int j = y; j < y + h; j++)
    for (int i = x; i < x + w; i++) putPixel(i, j, c);
}
static void drawLine(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b, bool glow = true) {
  int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
  int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  while (true) {
    addPixel(x0, y0, r, g, b);
    if (glow) {
      addPixel(x0 + 1, y0, r >> 2, g >> 2, b >> 2);
      addPixel(x0 - 1, y0, r >> 2, g >> 2, b >> 2);
      addPixel(x0, y0 + 1, r >> 2, g >> 2, b >> 2);
      addPixel(x0, y0 - 1, r >> 2, g >> 2, b >> 2);
    }
    if (x0 == x1 && y0 == y1) break;
    int e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}
static void drawGlow(int cx, int cy, int radius, uint8_t r, uint8_t g, uint8_t b, float intensity = 1.0f) {
  for (int dy = -radius; dy <= radius; dy++) {
    for (int dx = -radius; dx <= radius; dx++) {
      float d = sqrtf((float)dx * dx + (float)dy * dy);
      if (d > radius) continue;
      float k = (1.0f - d / radius) * intensity;
      addPixel(cx + dx, cy + dy, (uint8_t)(r * k), (uint8_t)(g * k), (uint8_t)(b * k));
    }
  }
}
static void drawStar(int cx, int cy, float rOuter, float rInner, uint8_t r, uint8_t g, uint8_t b, float rot) {
  for (int i = 0; i < 8; i++) {
    float a1 = rot + i * PI / 4.0f;
    float a2 = a1 + PI / 8.0f;
    float a0 = a1 - PI / 8.0f;
    drawLine(cx + (int)(cosf(a0) * rInner), cy + (int)(sinf(a0) * rInner),
             cx + (int)(cosf(a1) * rOuter), cy + (int)(sinf(a1) * rOuter), r, g, b);
    drawLine(cx + (int)(cosf(a1) * rOuter), cy + (int)(sinf(a1) * rOuter),
             cx + (int)(cosf(a2) * rInner), cy + (int)(sinf(a2) * rInner), r, g, b);
  }
}

// ==================== 硬件初始化 ====================
static bool i2cWriteReg(uint8_t addr, uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static bool i2cReadRegs(uint8_t addr, uint8_t reg, uint8_t *buf, int len) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission() != 0) return false;
  Wire.requestFrom((int)addr, len);
  int i = 0;
  while (Wire.available() && i < len) buf[i++] = Wire.read();
  return i == len;
}
static void initIMU() {
  // 照官方 bsp_qmi8658.c 的初始化序列
  i2cWriteReg(0x6B, 0x60, 0xB0); // RESET
  delay(5);
  i2cWriteReg(0x6B, 0x02, 0x40); // CTRL1
  i2cWriteReg(0x6B, 0x08, 0x03); // CTRL7: enable accel + gyro
  i2cWriteReg(0x6B, 0x03, 0x95); // CTRL2: accel ODR / ±4g
  i2cWriteReg(0x6B, 0x04, 0xD5); // CTRL3: gyro ODR / range
}
static void readIMU() {
  uint8_t st;
  if (!i2cReadRegs(0x6B, 0x2E, &st, 1)) return; // STATUS0
  if (st & 0x01) {
    uint8_t buf[6];
    if (i2cReadRegs(0x6B, 0x35, buf, 6)) {      // AX_L .. AZ_H
      accX = (int16_t)(buf[0] | (buf[1] << 8));
      accY = (int16_t)(buf[2] | (buf[3] << 8));
      accZ = (int16_t)(buf[4] | (buf[5] << 8));
      imuAlive = true;
    }
  }
}
static void readTouch() {
  // CST816：从 0x02 连续读 5 字节 (finger_num, X[11:8], X[7:0], Y[11:8], Y[7:0])
  uint8_t buf[5];
  if (!i2cReadRegs(0x15, 0x02, buf, 5)) { touched = false; return; }
  int num = buf[0] & 0x0F;
  if (num > 0) {
    touched = true;
    touchX = ((buf[1] & 0x0F) << 8) | buf[2];
    touchY = ((buf[3] & 0x0F) << 8) | buf[4];
    if (touchX >= TFT_W) touchX = TFT_W - 1;
    if (touchY >= TFT_H) touchY = TFT_H - 1;
  } else {
    touched = false;
  }
}

// ==================== 场景元素初始化 ====================
static void initScene() {
  for (int i = 0; i < NUM_LIGHTS; i++) {
    float y = TREE_TOP + 18 + (float)random(0, 1000) / 1000.0f * (TREE_BOTTOM - TREE_TOP - 30);
    float halfW = (y - TREE_TOP) / (float)(TREE_BOTTOM - TREE_TOP) * TREE_HALF_W * 0.86f;
    lights[i].y = y;
    lights[i].x = TREE_CX + (float)random(-1000, 1000) / 1000.0f * halfW;
    lights[i].color = i % 6;
    lights[i].phase = (float)random(0, 1000) / 1000.0f * TWO_PI;
    lights[i].speed = 2.0f + (float)random(0, 1000) / 1000.0f * 5.0f;
  }
  for (int i = 0; i < NUM_SNOW; i++) {
    snow[i].x = random(0, TFT_W);
    snow[i].y = random(0, TFT_H);
    snow[i].vy = 0.3f + (float)random(0, 1000) / 1000.0f * 0.9f;
    snow[i].drift = (float)random(-500, 500) / 1000.0f * 0.6f;
    snow[i].size = random(0, 3) == 0 ? 2 : 1;
  }
  for (int i = 0; i < NUM_SPARKS; i++) {
    sparks[i].life = 0;
  }
}
static void burstSparks(int cx, int cy, int count = 26) {
  for (int i = 0; i < count; i++) {
    int idx = sparkHead++ % NUM_SPARKS;
    float a = (float)random(0, 3600) / 3600.0f * TWO_PI;
    float sp = 0.8f + (float)random(0, 1000) / 1000.0f * 3.2f;
    sparks[idx].x = cx;
    sparks[idx].y = cy;
    sparks[idx].vx = cosf(a) * sp;
    sparks[idx].vy = sinf(a) * sp - 0.8f;
    sparks[idx].maxLife = 24 + random(0, 18);
    sparks[idx].life = sparks[idx].maxLife;
    sparks[idx].color = random(0, 6);
  }
}

// ==================== 按键检测 ====================
static bool lastBoot = true, lastPlus = true, lastPwr = true;
static void pollButtons() {
  bool b = digitalRead(KEY_BOOT);
  if (b == LOW && lastBoot == HIGH) {
    themeIdx = (themeIdx + 1) % THEME_COUNT;
    boostUntilMs = millis() + 600;
  }
  lastBoot = b;
  bool p = digitalRead(KEY_PLUS);
  if (p == LOW && lastPlus == HIGH) {
    lightMode = (lightMode + 1) % 3;
  }
  lastPlus = p;
  bool w = digitalRead(KEY_PWR);
  if (w == LOW && lastPwr == HIGH) {
    screenOn = !screenOn;
    digitalWrite(LCD_BL, screenOn ? HIGH : LOW);
  }
  lastPwr = w;
}

// ==================== 主渲染 ====================
static void render(float t) {
  const Theme &th = THEMES[themeIdx];
  uint16_t bg = rgb565(th.bg[0], th.bg[1], th.bg[2]);

  // 背景
  for (int i = 0; i < TFT_W * TFT_H; i++) fb[i] = bg;

  // 远景 synthwave 网格地平线
  for (int y = 205; y < TFT_H; y += 10) {
    int a = (y - 205) / 3;
    for (int x = 0; x < TFT_W; x++) addPixel(x, y, 0, a, a + 6);
  }
  for (int x = TREE_CX; x < TFT_W; x += 24)
    drawLine(x, 205, TREE_CX + (x - TREE_CX) * 2, TFT_H, 0, 18, 26, false);
  for (int x = TREE_CX - 24; x >= 0; x -= 24)
    drawLine(x, 205, TREE_CX + (x - TREE_CX) * 2, TFT_H, 0, 18, 26, false);

  // 星空
  for (int i = 0; i < 40; i++) {
    int sx = (i * 97 + 13) % TFT_W;
    int sy = (i * 53 + 7) % 200;
    int tw = (int)((sinf(t * 2.0f + i) + 1.0f) * 45);
    addPixel(sx, sy, tw, tw, tw + 12);
  }

  // 树干
  fillRect(TREE_CX - 6, TREE_BOTTOM, 12, 16, rgb565(th.trunk[0], th.trunk[1], th.trunk[2]));
  fillRect(TREE_CX - 8, TREE_BOTTOM + 13, 16, 3, rgb565(th.trunk[0] / 2, th.trunk[1] / 2, th.trunk[2] / 2));

  // 树：分层锯齿松枝 + 霓虹描边
  for (int layer = 0; layer < TREE_LAYERS; layer++) {
    float f0 = (float)layer / TREE_LAYERS;
    float f1 = (float)(layer + 1) / TREE_LAYERS;
    int yTop = TREE_TOP + (int)(f0 * (TREE_BOTTOM - TREE_TOP));
    int yBot = TREE_TOP + (int)(f1 * (TREE_BOTTOM - TREE_TOP)) + 8;
    float wTop = f0 * TREE_HALF_W * 0.55f;
    float wBot = f1 * TREE_HALF_W;
    // 描边（左右两条 + 底部锯齿）
    uint8_t r = th.treeA[0], g = th.treeA[1], b = th.treeA[2];
    if (layer % 2 == 1) { r = th.treeB[0]; g = th.treeB[1]; b = th.treeB[2]; }
    drawLine(TREE_CX - (int)wTop, yTop, TREE_CX - (int)wBot, yBot, r, g, b);
    drawLine(TREE_CX + (int)wTop, yTop, TREE_CX + (int)wBot, yBot, r, g, b);
    for (int x = TREE_CX - (int)wBot; x <= TREE_CX + (int)wBot; x += 6) {
      drawLine(x, yBot, x + 3, yBot - 5, r >> 1, g >> 1, b >> 1, false);
    }
  }
  // 树干两侧斜线，让轮廓更饱满
  drawLine(TREE_CX, TREE_TOP, TREE_CX - TREE_HALF_W, TREE_BOTTOM,
           th.treeA[0], th.treeA[1], th.treeA[2], false);
  drawLine(TREE_CX, TREE_TOP, TREE_CX + TREE_HALF_W, TREE_BOTTOM,
           th.treeB[0], th.treeB[1], th.treeB[2], false);

  // 树顶星
  float pulse = (sinf(t * 3.0f) + 1.0f) * 0.5f;
  drawGlow(TREE_CX, TREE_TOP - 6, 20, th.star[0], th.star[1], th.star[2], 0.35f + 0.35f * pulse);
  drawStar(TREE_CX, TREE_TOP - 6, 11 + 2 * pulse, 4.5f,
           th.star[0], th.star[1], th.star[2], t * 0.6f);

  // 彩灯
  bool boost = millis() < boostUntilMs;
  for (int i = 0; i < NUM_LIGHTS; i++) {
    Light &L = lights[i];
    float br;
    if (lightMode == 0) br = 0.75f;
    else if (lightMode == 1) br = 0.25f + 0.75f * (0.5f + 0.5f * sinf(t * 2.5f + L.phase));
    else br = 0.35f + 0.65f * (0.5f + 0.5f * sinf(t * 9.0f + L.phase * 3));
    if (boost) br = 1.0f;
    uint8_t *c = th.lights[L.color];
    float blink = 0.55f + 0.45f * sinf(t * L.speed + L.phase);
    float k = br * (0.4f + 0.6f * blink);
    drawGlow((int)L.x, (int)L.y, 5, (uint8_t)(c[0] * k), (uint8_t)(c[1] * k), (uint8_t)(c[2] * k), 0.9f);
    addPixel((int)L.x, (int)L.y, c[0], c[1], c[2]);
  }

  // 雪花
  for (int i = 0; i < NUM_SNOW; i++) {
    Snow &s = snow[i];
    if (screenOn) {
      fillRect((int)s.x, (int)s.y, s.size, s.size, rgb565(150, 210, 255));
    }
  }

  // 烟花粒子
  for (int i = 0; i < NUM_SPARKS; i++) {
    Spark &sp = sparks[i];
    if (sp.life <= 0) continue;
    uint8_t *c = th.lights[sp.color];
    float k = sp.life / sp.maxLife;
    drawGlow((int)sp.x, (int)sp.y, 3, (uint8_t)(c[0] * k), (uint8_t)(c[1] * k), (uint8_t)(c[2] * k), 0.8f);
  }

  // 一次性刷到屏幕
  gfx->draw16bitRGBBitmap(0, 0, fb, TFT_W, TFT_H);

  // 屏幕文字（直接叠在屏幕上，不占帧缓冲）
  gfx->setTextColor(rgb565(th.star[0], th.star[1], th.star[2]));
  gfx->setTextSize(1);
  gfx->setCursor(52, 226);
  gfx->print("MERRY CHRISTMAS");
  gfx->setTextColor(rgb565(th.treeA[0], th.treeA[1], th.treeA[2]));
  gfx->setCursor(84, 8);
  gfx->print(th.name);
}

// ==================== setup / loop ====================
void setup() {
  Serial.begin(115200); // 需开启 "USB CDC On Boot" 才能看到输出
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, HIGH);
  pinMode(KEY_BOOT, INPUT_PULLUP);
  pinMode(KEY_PLUS, INPUT_PULLUP);
  pinMode(KEY_PWR,  INPUT_PULLUP);
  pinMode(TP_RST, OUTPUT);
  digitalWrite(TP_RST, HIGH);
  pinMode(TP_INT, INPUT_PULLUP);

  gfx->begin();
  gfx->fillScreen(BLACK);

  // PSRAM 帧缓冲，失败则退回内部 SRAM
  fb = (uint16_t *)ps_malloc(TFT_W * TFT_H * sizeof(uint16_t));
  if (!fb) fb = (uint16_t *)malloc(TFT_W * TFT_H * sizeof(uint16_t));

  Wire.begin(I2C_SDA, I2C_SCL, 400000);
  initIMU();
  initScene();
  t0 = millis();
  Serial.println("Cyber Christmas Tree ready.");
}

void loop() {
  pollButtons();
  readTouch();
  readIMU();

  // 触摸：炸烟花 + 树灯加速
  if (touched) {
    static uint32_t lastTap = 0;
    if (millis() - lastTap > 120) {
      burstSparks(touchX, touchY);
      boostUntilMs = millis() + 700;
      lastTap = millis();
    }
  }

  // 摇一摇：|acc| 明显偏离 1g 静止值(约8192 @±4g) 即触发
  int64_t ax = accX, ay = accY, az = accZ;
  uint64_t mag2 = (uint64_t)(ax * ax + ay * ay + az * az);
  if (imuAlive && mag2 > 15000ULL * 15000ULL && millis() - lastShakeMs > 900) {
    lastShakeMs = millis();
    themeIdx = (themeIdx + 1) % THEME_COUNT;
    boostUntilMs = millis() + 1500;
    burstSparks(TREE_CX, TREE_TOP + 40, 40);
    for (int i = 0; i < NUM_SNOW; i++) snow[i].y = random(0, 120);
  }

  // 更新雪花
  float wind = (millis() < boostUntilMs) ? 1.8f : 1.0f;
  for (int i = 0; i < NUM_SNOW; i++) {
    Snow &s = snow[i];
    s.y += s.vy * wind;
    s.x += s.drift * wind;
    if (s.y >= TFT_H) { s.y = -2; s.x = random(0, TFT_W); }
    if (s.x < 0) s.x += TFT_W;
    if (s.x >= TFT_W) s.x -= TFT_W;
  }
  // 更新烟花粒子
  for (int i = 0; i < NUM_SPARKS; i++) {
    Spark &sp = sparks[i];
    if (sp.life <= 0) continue;
    sp.x += sp.vx;
    sp.y += sp.vy;
    sp.vy += 0.06f;
    sp.vx *= 0.985f;
    sp.life -= 1;
  }

  if (screenOn) render((millis() - t0) / 1000.0f);
  delay(1000 / FPS);
}
