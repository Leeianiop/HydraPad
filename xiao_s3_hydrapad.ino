#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "driver/i2s.h"
#include "esp_camera.h"

static const float    MAX_DROPLETS           = 8.0f;
static const float    START_DROPLETS         = 6.0f;
static const float    DECAY_MIN_PER_DROPLET  = 20.0f;
static const float    SIP_ML                 = 30.0f;
static const float    ML_PER_DROPLET         = 60.0f;
static const int      DAILY_GOAL_ML          = 2000;
static const int      DEFAULT_MIN_DROPLETS   = 3;
static const uint32_t SNOOZE_MS              = 5UL * 60UL * 1000UL;
static const uint32_t ALARM_ON_MS            = 90UL * 1000UL;
static const uint32_t ALARM_OFF_MS           = 60UL * 1000UL;
static const int16_t  ALARM_AMPLITUDE        = 32000;
static const int16_t  CHIRP_AMPLITUDE        = 9000;

#define PIN_KEY1       1
#define PIN_KEY2       2
#define PIN_KEY3       3
#define PIN_KEY4       4
#define PIN_I2S_DIN    5
#define PIN_I2S_BCLK   6
#define PIN_I2S_LRC    43
#define PIN_OLED_SDA   8
#define PIN_OLED_SCL   9

#define PWDN_GPIO_NUM   -1
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM   10
#define SIOD_GPIO_NUM   40
#define SIOC_GPIO_NUM   39
#define Y9_GPIO_NUM     48
#define Y8_GPIO_NUM     11
#define Y7_GPIO_NUM     12
#define Y6_GPIO_NUM     14
#define Y5_GPIO_NUM     16
#define Y4_GPIO_NUM     18
#define Y3_GPIO_NUM     17
#define Y2_GPIO_NUM     15
#define VSYNC_GPIO_NUM  38
#define HREF_GPIO_NUM   47
#define PCLK_GPIO_NUM   13

#define FRAME_SIZE    FRAMESIZE_HVGA
#define JPEG_QUALITY  15

#define SAMPLE_RATE   16000

static const uint8_t MAGIC[4] = {0xAA, 0x55, 0xAA, 0x55};

static const uint8_t DROP_EMPTY[] PROGMEM = {
  0x00, 0x00, 0x01, 0x80,
  0x02, 0x40, 0x02, 0x40,
  0x04, 0x20, 0x08, 0x10,
  0x10, 0x08, 0x10, 0x08,
  0x20, 0x04, 0x20, 0x04,
  0x20, 0x04, 0x20, 0x04,
  0x10, 0x08, 0x10, 0x08,
  0x0C, 0x30, 0x03, 0xC0,
};
static const uint8_t DROP_HALF[] PROGMEM = {
  0x00, 0x00, 0x01, 0x80,
  0x02, 0x40, 0x02, 0x40,
  0x04, 0x20, 0x08, 0x10,
  0x10, 0x08, 0x10, 0x08,
  0x20, 0x04, 0x20, 0x04,
  0x3F, 0xFC, 0x3F, 0xFC,
  0x1F, 0xF8, 0x1F, 0xF8,
  0x0F, 0xF0, 0x03, 0xC0,
};
static const uint8_t DROP_FULL[] PROGMEM = {
  0x00, 0x00, 0x01, 0x80,
  0x03, 0xC0, 0x03, 0xC0,
  0x07, 0xE0, 0x0F, 0xF0,
  0x1F, 0xF8, 0x1F, 0xF8,
  0x3F, 0xFC, 0x3F, 0xFC,
  0x3F, 0xFC, 0x3F, 0xFC,
  0x1F, 0xF8, 0x1F, 0xF8,
  0x0F, 0xF0, 0x03, 0xC0,
};

static volatile uint32_t g_sipEvents      = 0;
static volatile uint32_t g_testAlarmUntil = 0;
static volatile bool     g_alarmSound     = false;
static volatile uint32_t g_chirp          = 0;
static volatile bool     g_cameraOK       = false;

static Adafruit_SSD1306 display(128, 64, &Wire, -1);
static Preferences prefs;

static void fmtAgo(char *out, size_t n, uint32_t lastMs, bool never) {
  if (never) { snprintf(out, n, "never"); return; }
  uint32_t s = (millis() - lastMs) / 1000;
  if (s < 60)        snprintf(out, n, "%lus", (unsigned long)s);
  else if (s < 3600) snprintf(out, n, "%lum", (unsigned long)(s / 60));
  else               snprintf(out, n, "%luh%02lum", (unsigned long)(s / 3600), (unsigned long)((s % 3600) / 60));
}

static void fmtDur(char *out, size_t n, uint32_t sec) {
  if (sec < 3600) snprintf(out, n, "%lum", (unsigned long)(sec / 60));
  else            snprintf(out, n, "%luh%02lum", (unsigned long)(sec / 3600), (unsigned long)((sec % 3600) / 60));
}

static void drawDroplets(float level, int minDrops) {
  for (int i = 0; i < (int)MAX_DROPLETS; i++) {
    float v = level - i;
    const uint8_t *bmp = (v >= 0.75f) ? DROP_FULL : (v >= 0.25f ? DROP_HALF : DROP_EMPTY);
    display.drawBitmap(i * 16, 0, bmp, 16, 16, SSD1306_WHITE);
  }

  int mx = minDrops * 16;
  display.fillTriangle(mx, 17, mx - 3, 21, mx + 3, 21, SSD1306_WHITE);
}

struct Key {
  uint8_t  pin;
  bool     down;
  bool     longDone;
  uint32_t changedAt;
  uint32_t pressedAt;
};

static void uiTask(void *) {

  prefs.begin("hydra", false);
  uint32_t totalSips = prefs.getUInt("sips", 0);
  float    totalMl   = prefs.getFloat("ml", 0.0f);
  int      minDrops  = prefs.getInt("min", DEFAULT_MIN_DROPLETS);
  if (minDrops < 1 || minDrops > 7) minDrops = DEFAULT_MIN_DROPLETS;

  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  uint8_t addr = 0x3C;
  Wire.beginTransmission(0x3C);
  if (Wire.endTransmission() != 0) {
    Wire.beginTransmission(0x3D);
    if (Wire.endTransmission() == 0) addr = 0x3D;
  }
  bool oledOK = display.begin(SSD1306_SWITCHCAPVCC, addr, true, false);
  if (oledOK) {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    display.setTextSize(2);
    display.setCursor(8, 20);
    display.print("HydraPad");
    display.display();
  }

  Key keys[4] = {{PIN_KEY1, false, false, 0, 0}, {PIN_KEY2, false, false, 0, 0},
                 {PIN_KEY3, false, false, 0, 0}, {PIN_KEY4, false, false, 0, 0}};
  for (auto &k : keys) pinMode(k.pin, INPUT_PULLUP);

  float    level      = START_DROPLETS;
  uint32_t seenSips   = g_sipEvents;
  uint32_t lastSipMs  = 0;
  bool     everSipped = false;
  uint32_t snoozeUntil = 0;
  bool     alarmRunning = false;
  uint32_t alarmStart = 0;
  int      page = 0;
  uint32_t lastDraw = 0;
  uint32_t lastTick = millis();
  const uint32_t bootMs = millis();

  auto saveStats = [&]() {
    prefs.putUInt("sips", totalSips);
    prefs.putFloat("ml", totalMl);
  };
  auto addSip = [&]() {
    level += SIP_ML / ML_PER_DROPLET;
    if (level > MAX_DROPLETS) level = MAX_DROPLETS;
    totalMl += SIP_ML;
    totalSips++;
    lastSipMs = millis();
    everSipped = true;
    g_chirp++;
    saveStats();
  };

  vTaskDelay(pdMS_TO_TICKS(1200));

  for (;;) {
    uint32_t now = millis();
    float dt = (now - lastTick) / 1000.0f;
    lastTick = now;

    uint32_t ev = g_sipEvents;
    while (seenSips != ev) { addSip(); seenSips++; }

    level -= dt / (DECAY_MIN_PER_DROPLET * 60.0f);
    if (level < 0) level = 0;

    for (int i = 0; i < 4; i++) {
      Key &k = keys[i];
      bool pressed = (digitalRead(k.pin) == LOW);
      if (pressed != k.down && now - k.changedAt > 30) {
        k.changedAt = now;
        k.down = pressed;
        if (pressed) { k.pressedAt = now; k.longDone = false; }
        else if (!k.longDone) {
          if (i == 0) addSip();
          else if (i == 1) snoozeUntil = now + SNOOZE_MS;
          else if (i == 2) page = (page + 1) % 2;
          else if (i == 3) {
            minDrops++;
            if (minDrops > 6) minDrops = 2;
            prefs.putInt("min", minDrops);
          }
        }
      }
      if (i == 3 && k.down && !k.longDone && now - k.pressedAt >= 2000) {
        k.longDone = true;
        totalSips = 0; totalMl = 0; everSipped = false; level = START_DROPLETS;
        saveStats();
      }
    }

    bool needWater = (level < (float)minDrops) || (now < g_testAlarmUntil);
    bool snoozed   = (now < snoozeUntil) && (now >= g_testAlarmUntil);
    bool wantAlarm = needWater && !snoozed;
    bool sound = false;
    if (wantAlarm) {
      if (!alarmRunning) { alarmRunning = true; alarmStart = now; }
      sound = ((now - alarmStart) % (ALARM_ON_MS + ALARM_OFF_MS)) < ALARM_ON_MS;
    } else {
      alarmRunning = false;
    }
    g_alarmSound = sound;

    if (oledOK && now - lastDraw >= 200) {
      lastDraw = now;
      char a[24], b[24];
      display.clearDisplay();
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);

      if (page == 0) {
        drawDroplets(level, minDrops);
        int pct = (int)(100.0f * totalMl / DAILY_GOAL_ML);
        if (pct > 999) pct = 999;
        display.setCursor(0, 24);
        display.printf("%d/%dml  %d%%", (int)totalMl, DAILY_GOAL_ML, pct);
        fmtAgo(a, sizeof(a), lastSipMs, !everSipped);
        display.setCursor(0, 34);
        display.printf("Sips %lu  Last %s", (unsigned long)totalSips, a);
        display.setCursor(0, 44);
        display.printf("Lvl %.1f/%d  Min %d", level, (int)MAX_DROPLETS, minDrops);
        display.setCursor(0, 54);
        if (wantAlarm)      display.print(">> DRINK WATER NOW <<");
        else if (snoozed)   display.printf("Snoozed %lum", (unsigned long)((snoozeUntil - now) / 60000 + 1));
        else                display.print("Hydration OK");
      } else {
        display.setTextSize(2);
        display.setCursor(0, 0);
        display.printf("%d ml", (int)totalMl);
        display.setTextSize(1);

        display.drawRect(0, 19, 128, 8, SSD1306_WHITE);
        int fill = (int)(126.0f * totalMl / DAILY_GOAL_ML);
        if (fill > 126) fill = 126;
        if (fill > 0) display.fillRect(1, 20, fill, 6, SSD1306_WHITE);
        display.setCursor(0, 31);
        display.printf("Sips %lu (~%dml each)", (unsigned long)totalSips, (int)SIP_ML);
        display.setCursor(0, 41);
        if (level > (float)minDrops) {
          fmtDur(b, sizeof(b), (uint32_t)((level - minDrops) * DECAY_MIN_PER_DROPLET * 60.0f));
          display.printf("Next alarm in %s", b);
        } else {
          display.print("Alarm level reached");
        }
        fmtDur(b, sizeof(b), (now - bootMs) / 1000);
        display.setCursor(0, 51);
        display.printf("Up %s  Cam %s", b, g_cameraOK ? "OK" : "ERR");
      }

      display.invertDisplay(sound && ((now / 400) % 2 == 0));
      display.display();
    }

    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

static void playTone(float freq, int ms, int16_t amp) {
  static int16_t buf[256 * 2];
  int frames = (SAMPLE_RATE * ms) / 1000;
  float phase = 0.0f, step = freq / SAMPLE_RATE;
  while (frames > 0) {
    int n = frames > 256 ? 256 : frames;
    for (int i = 0; i < n; i++) {
      phase += step; if (phase >= 1.0f) phase -= 1.0f;
      int16_t s = (phase < 0.5f) ? amp : (int16_t)-amp;
      buf[2 * i] = s; buf[2 * i + 1] = s;
    }
    size_t w;
    i2s_write(I2S_NUM_0, buf, n * 4, &w, portMAX_DELAY);
    frames -= n;
  }
}

static void audioTask(void *) {
  i2s_config_t cfg;
  memset(&cfg, 0, sizeof(cfg));
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  cfg.sample_rate = SAMPLE_RATE;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  cfg.dma_buf_count = 4;
  cfg.dma_buf_len = 256;
  cfg.use_apll = false;
  cfg.tx_desc_auto_clear = true;
  i2s_driver_install(I2S_NUM_0, &cfg, 0, NULL);

  i2s_pin_config_t pins;
  memset(&pins, 0, sizeof(pins));
  pins.mck_io_num = I2S_PIN_NO_CHANGE;
  pins.bck_io_num = PIN_I2S_BCLK;
  pins.ws_io_num = PIN_I2S_LRC;
  pins.data_out_num = PIN_I2S_DIN;
  pins.data_in_num = I2S_PIN_NO_CHANGE;
  i2s_set_pin(I2S_NUM_0, &pins);

  static int16_t buf[256 * 2];
  float phase = 0.0f, sweep = 0.0f;
  uint32_t chirpSeen = g_chirp;

  for (;;) {
    if (g_alarmSound) {
      chirpSeen = g_chirp;

      for (int i = 0; i < 256; i++) {
        sweep += 2.5f / SAMPLE_RATE; if (sweep >= 1.0f) sweep -= 1.0f;
        float tri = fabsf(2.0f * sweep - 1.0f);
        float f = 1500.0f + 2000.0f * tri;
        phase += f / SAMPLE_RATE; if (phase >= 1.0f) phase -= 1.0f;
        int16_t s = (phase < 0.5f) ? ALARM_AMPLITUDE : (int16_t)-ALARM_AMPLITUDE;
        buf[2 * i] = s; buf[2 * i + 1] = s;
      }
      size_t w;
      i2s_write(I2S_NUM_0, buf, sizeof(buf), &w, portMAX_DELAY);
    } else if (g_chirp != chirpSeen) {
      chirpSeen = g_chirp;
      playTone(880.0f, 90, CHIRP_AMPLITUDE);
      playTone(1320.0f, 130, CHIRP_AMPLITUDE);
    } else {
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
}

static bool initCamera() {
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk  = XCLK_GPIO_NUM;
  config.pin_pclk  = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href  = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn  = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.frame_size   = FRAME_SIZE;
  config.jpeg_quality = JPEG_QUALITY;
  config.fb_count     = 2;
  config.fb_location  = CAMERA_FB_IN_PSRAM;
  config.grab_mode    = CAMERA_GRAB_LATEST;
  return esp_camera_init(&config) == ESP_OK;
}

void setup() {
  Serial.setTxBufferSize(32768);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(1000);

  g_cameraOK = initCamera();

  xTaskCreatePinnedToCore(uiTask,    "ui",    8192, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(audioTask, "audio", 6144, NULL, 2, NULL, 0);
}

void loop() {

  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'S') g_sipEvents++;
    else if (c == 'A') g_testAlarmUntil = millis() + 3000;
  }

  if (!g_cameraOK) { delay(20); return; }

  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    delay(5);
    return;
  }

  uint32_t len = fb->len;
  Serial.write(MAGIC, sizeof(MAGIC));
  Serial.write((uint8_t *)&len, sizeof(len));
  Serial.write(fb->buf, fb->len);

  esp_camera_fb_return(fb);
}
