#include <TFT_eSPI.h>
#include <Wire.h>
#include <SensorQMI8658.hpp>
#include <esp_heap_caps.h>
#include "Scene.h"
#include "Motion.h"
#include "Shake.h"
struct Gesture { TapEvent tap; int shake; };

TFT_eSPI tft;
SensorQMI8658 imu;
uint16_t *pixels;
portMUX_TYPE motionLock = portMUX_INITIALIZER_UNLOCKED;
float latestTilt, latestMagnitude, maxTransient2;
uint32_t taps, samples, consumed, frames, previousFrame, reportAt;
bool sensorOK, gyroOK;
QueueHandle_t tapEvents;

bool startIMU() {
  constexpr int sda = 47, scl = 48;
  Wire.begin(sda, scl);
  if (!imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS, sda, scl))
    return false;
  // Keep the bandwidth for a short tap. Motion applies a separate tilt filter.
  if (imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G, SensorQMI8658::ACC_ODR_500Hz,
                              SensorQMI8658::LPF_MODE_2, false, false) != 0)
    return false;
  Wire.setClock(400000);
  gyroOK = imu.configGyroscope(SensorQMI8658::GYR_RANGE_256DPS, SensorQMI8658::GYR_ODR_448_4Hz,
                               SensorQMI8658::LPF_MODE_2, false, false) == 0;
  if (gyroOK) {
    imu.enableGyroscope();
    gyroOK = imu.isEnableGyroscope();
  }
  imu.enableAccelerometer();
  return imu.isEnableAccelerometer();
}
void sampleMotion(void *) {
  Motion motion;
  Shake shake;
  TickType_t wake = xTaskGetTickCount();
  for (;;) {
    float x, y, z;
    if (imu.getDataReady() && imu.getAccelerometer(x, y, z)) {
      float gx, gy, gz;
      bool haveGyro = gyroOK && imu.getGyroscope(gx, gy, gz);
      const uint32_t now=millis();
      // The screen turns around its normal, so both in-plane IMU axes reverse.
      x = -x;
      y = -y;
      const int gust=shake.sample(x,y,z,now);
      bool tapped=motion.sample(x,y,z,now,haveGyro?-gy:0.f) && !shake.inSwing(now);
      if(gust || tapped){
        const Gesture event={motion.tap,gust};
        const bool queued=xQueueSend(tapEvents,&event,0)==pdTRUE;
        tapped=tapped && queued && !gust;
      }
      float mag = sqrtf(x * x + y * y + z * z);
      portENTER_CRITICAL(&motionLock);
      latestTilt = motion.tilt;
      latestMagnitude = mag;
      maxTransient2 = fmaxf(maxTransient2, motion.transient2);
      ++samples;
      if (tapped)
        ++taps;
      portEXIT_CRITICAL(&motionLock);
    }
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(2));
  }
}
void setup() {
  Serial.begin(115200);
  tft.init();
  tft.setRotation(2);
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, TFT_BACKLIGHT_ON);
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);
  const size_t bytes = Scene::Side * Scene::Side * sizeof(uint16_t);
  pixels = (uint16_t *)heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!pixels)
    pixels = (uint16_t *)ps_malloc(bytes);
  if (!pixels) {
    Serial.println("No frame buffer");
    tft.drawString("Frame buffer unavailable", 8, 110);
    for (;;)
      delay(1000);
  }
  Scene::begin(pixels);
  tapEvents = xQueueCreate(12, sizeof(Gesture));
  sensorOK = tapEvents && startIMU();
  if (sensorOK)
    sensorOK = xTaskCreatePinnedToCore(sampleMotion, "QMI8658", 4096, nullptr, 2, nullptr, 0) ==
               pdPASS;
  Serial.printf("PointSanta V2.17 (180 deg) | 240x240 ST7789 | QMI8658=%s gyro=%s | PSRAM=%u\n",
                sensorOK ? "ready" : "unavailable", gyroOK ? "ready" : "unavailable",
                ESP.getPsramSize());
  reportAt = millis();
  previousFrame = reportAt - 40;
}
void loop() {
  uint32_t now = millis();
  if (now - previousFrame < 40) {
    delay(1);
    return;
  }
  float dt = fminf(.10f, (now - previousFrame) * .001f);
  previousFrame = now;
  portENTER_CRITICAL(&motionLock);
  float tilt = latestTilt, magnitude = latestMagnitude, peak2 = maxTransient2;
  if (now - reportAt >= 3000)
    maxTransient2 = 0;
  uint32_t count = taps, reads = samples;
  portEXIT_CRITICAL(&motionLock);
  Gesture event;
  while (tapEvents && xQueueReceive(tapEvents, &event, 0) == pdTRUE) {
    if(event.shake){
      Scene::startBlizzard(event.shake);
      Serial.printf("blizzard direction=%d flakes=%d\n",event.shake,Scene::flakeCount());
      continue;
    }
    const TapEvent &tap=event.tap;
    int added = Scene::snowfallBurst(tap.column);
    ++consumed;
    Serial.printf("tap=%u centerX=%d flakes=%d added=%d overflow=%d gift=%s giftX=%d dx=%.3f dz=%.3f roll=%.1f\n",
                  consumed, tap.column, Scene::flakeCount(), added, 80 - added, Scene::droppingStocking()?"stocking":"box", Scene::lastGiftX(), tap.dx, tap.dz,
                  tap.rollRate);
  }
  Scene::frame(dt, tilt);
  tft.pushImage(0, 0, Scene::Side, Scene::Side, pixels);
  ++frames;
  if (now - reportAt >= 3000) {
    Serial.printf("PointSanta fps=%.1f flakes=%d taps=%u samples=%u tilt=%.3f accel=%.2fg "
                  "transient=%.3fg localLanded=%u airPickups=%u groundPickups=%u\n",
                  1000.f * frames / (now - reportAt), Scene::flakeCount(), count, reads, tilt,
                  magnitude, sqrtf(peak2), Scene::landedSnow(), Scene::caughtInAir(), Scene::caughtOnGround());
    reportAt = now;
    frames = 0;
  }
}
