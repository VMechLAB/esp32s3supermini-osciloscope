/*
 * ESP32-S3 SuperMini Dual-Channel Oscilloscope and a PWM generator
 * Firmware for web UI (Web Serial) + OLED display
 * 
 * Protocol:
 *   - ASCII commands (newline terminated):
 *       START          -> begin continuous streaming
 *       STOP           -> stop streaming
 *       SINGLE         -> capture 2000 samples, send, then "SINGLE_DONE"
 *       RATE:<hz>      -> set sample rate (e.g. RATE:20000)
 *       CH1:<0|1>      -> enable/disable channel 1
 *       CH2:<0|1>      -> enable/disable channel 2
 *       CH3:<var>      -> Change the frequency and duty cycles
 *         Made by : VMechLAB - Vasilije Jovanovic
 */


#include <U8g2lib.h>

// pins
#define CH1_PIN  1
#define CH2_PIN  2
#define GEN_PIN  3
#define I2C_SDA  8
#define I2C_SCL  9

U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE, I2C_SCL, I2C_SDA);

// signal generator (PWM)
#define GEN_RES   8
uint32_t genFreq = 1000;
uint8_t  genDuty = 128;

// scope settings
#define ADC_AVG   4
#define MAX_OLED  128
#define SINGLE_LEN 2000
#define FRAME_SZ  128

volatile uint32_t sps = 20000;
volatile bool ch1On = true, ch2On = true;
volatile bool running = false, single = false;

bool oledNeedsUpdate = true;

uint8_t frameBuf[4 + FRAME_SZ * 4];
uint16_t frameCnt = 0;

uint16_t oledBuf1[MAX_OLED], oledBuf2[MAX_OLED];
uint16_t oledHead = 0, oledLen = 0;
uint32_t lastOledUpdate = 0;

uint16_t single1[SINGLE_LEN], single2[SINGLE_LEN];
uint16_t singleIdx = 0;

String cmdBuf = "";

void setup() {
  Serial.begin(115200);
  while (!Serial) delay(10);   // wait for USB

  analogReadResolution(12);
  analogSetPinAttenuation(CH1_PIN, ADC_11db);
  analogSetPinAttenuation(CH2_PIN, ADC_11db);

  oled.begin();
  oled.setFont(u8g2_font_5x7_tf);
  oled.setContrast(100);

  pinMode(GEN_PIN, OUTPUT);
  ledcAttach(GEN_PIN, genFreq, GEN_RES);
  ledcWrite(GEN_PIN, genDuty);

  Serial.print("ESP32S3_SCOPE:v1.0\r\n");

  oled.clearBuffer();
  oled.drawStr(15, 10, "ESP32-S3 Osciloscope");
  oled.drawStr(40, 25, "By : User");
  oled.drawStr(0, 40, "CH1 GPIO1");
  oled.drawStr(0, 55, "CH2 GPIO2");
  oled.sendBuffer();
}

void loop() {
  handleSerial();

  if (!running) return;

  static uint32_t nextSample = 0;
  uint32_t now = micros();
  uint32_t interval = 1000000 / sps;
  if (now - nextSample < interval) return;
  nextSample += interval;

  uint16_t v1 = 0, v2 = 0;
  if (ch1On) {
    uint32_t sum = 0;
    for (int i = 0; i < ADC_AVG; i++) sum += analogRead(CH1_PIN);
    v1 = sum / ADC_AVG;
  }
  if (ch2On) {
    uint32_t sum = 0;
    for (int i = 0; i < ADC_AVG; i++) sum += analogRead(CH2_PIN);
    v2 = sum / ADC_AVG;
  }

  oledBuf1[oledHead] = v1;
  oledBuf2[oledHead] = v2;
  oledHead = (oledHead + 1) % MAX_OLED;
  if (oledLen < MAX_OLED) oledLen++;
  oledNeedsUpdate = true;

  if (!single) {
    int off = 4 + frameCnt * 4;
    frameBuf[off]     = highByte(v1);
    frameBuf[off + 1] = lowByte(v1);
    frameBuf[off + 2] = highByte(v2);
    frameBuf[off + 3] = lowByte(v2);
    if (++frameCnt >= FRAME_SZ) {
      sendFrame();
      frameCnt = 0;
    }
  } else {
    if (singleIdx < SINGLE_LEN) {
      single1[singleIdx] = v1;
      single2[singleIdx] = v2;
      if (++singleIdx >= SINGLE_LEN) {
        sendSingle();
        running = false;
        single = false;
        Serial.println("SINGLE_DONE");
      }
    }
  }

  if (oledNeedsUpdate && millis() - lastOledUpdate >= 250) {
    updateOled();
    lastOledUpdate = millis();
    oledNeedsUpdate = false;
  }
}

void sendFrame() {
  frameBuf[0] = 0xAA;
  frameBuf[1] = 0x55;
  frameBuf[2] = FRAME_SZ;
  Serial.write(frameBuf, 4 + FRAME_SZ * 4);
}

void sendSingle() {
  uint16_t idx = 0;
  while (idx < SINGLE_LEN) {
    uint8_t chunk = min(FRAME_SZ, SINGLE_LEN - idx);
    uint8_t tmp[4 + chunk * 4];
    tmp[0] = 0xAA; tmp[1] = 0x55; tmp[2] = chunk;
    for (uint8_t i = 0; i < chunk; i++) {
      int off = 4 + i * 4;
      tmp[off]     = highByte(single1[idx]);
      tmp[off + 1] = lowByte(single1[idx]);
      tmp[off + 2] = highByte(single2[idx]);
      tmp[off + 3] = lowByte(single2[idx]);
      idx++;
    }
    Serial.write(tmp, 4 + chunk * 4);
  }
}

void updateOled() {
  oled.clearBuffer();

  uint16_t lo = 4095, hi = 0;
  for (uint16_t i = 0; i < oledLen; i++) {
    uint16_t idx = (oledHead - oledLen + i + MAX_OLED) % MAX_OLED;
    uint16_t v = oledBuf1[idx];
    if (v < lo) lo = v;
    if (v > hi) hi = v;
    if (ch2On) {
      v = oledBuf2[idx];
      if (v < lo) lo = v;
      if (v > hi) hi = v;
    }
  }

  uint16_t range = hi - lo;
  if (range < 200) {
    lo = (lo + hi) / 2 - 100;
    hi = lo + 200;
  }
  lo = (lo > 50) ? lo - 50 : 0;
  hi = (hi < 4045) ? hi + 50 : 4095;

  uint16_t trigger = 0;
  bool trigged = false;
  uint16_t mid = (lo + hi) / 2;
  for (uint16_t i = 1; i < oledLen; i++) {
    uint16_t prev = (oledHead - oledLen + i - 1 + MAX_OLED) % MAX_OLED;
    uint16_t curr = (oledHead - oledLen + i + MAX_OLED) % MAX_OLED;
    if (oledBuf1[prev] < mid && oledBuf1[curr] >= mid) {
      trigger = i;
      trigged = true;
      break;
    }
  }
  if (!trigged) trigger = 0;

  // grid
  oled.setDrawColor(1);
  for (int x = 0; x <= 128; x += 12) oled.drawVLine(x, 0, 63);
  for (int y = 0; y <= 64; y += 16) oled.drawHLine(0, y, 127);

  // labels
  oled.setFont(u8g2_font_5x7_tf);
  float vMax = hi * 3.3 / 4095.0;
  float vMin = lo * 3.3 / 4095.0;
  float step = (vMax - vMin) / 4.0;
  char buf[8];
  dtostrf(vMax, 4, 2, buf); oled.drawStr(0, 6, buf);
  dtostrf(vMax - step, 4, 2, buf); oled.drawStr(0, 22, buf);
  dtostrf(vMax - 2*step, 4, 2, buf); oled.drawStr(0, 38, buf);
  dtostrf(vMax - 3*step, 4, 2, buf); oled.drawStr(0, 54, buf);

  if (oledLen > 2) {
    auto idxOf = [&](uint16_t i) {
      uint16_t idx = (trigger + i) % oledLen;
      return (oledHead - oledLen + idx + MAX_OLED) % MAX_OLED;
    };

    for (int i = 0; i < oledLen - 1; i++) {
      uint16_t a = idxOf(i), b = idxOf(i + 1);
      int x1 = map(i, 0, oledLen - 1, 0, 127);
      int x2 = map(i + 1, 0, oledLen - 1, 0, 127);
      int y1 = map(oledBuf1[a], lo, hi, 62, 2);
      int y2 = map(oledBuf1[b], lo, hi, 62, 2);
      oled.drawLine(x1, y1, x2, y2);
      if (y1 < 62) oled.drawLine(x1, y1 + 1, x2, y2 + 1);
    }

    if (ch2On) {
      for (int i = 0; i < oledLen; i += 2) {
        uint16_t idx = idxOf(i);
        int x = map(i, 0, oledLen - 1, 0, 127);
        int y = map(oledBuf2[idx], lo, hi, 62, 2);
        oled.drawPixel(x, y);
      }
    }
  }

  oled.setFont(u8g2_font_5x7_tf);
  oled.setCursor(0, 63);
  oled.print(running ? "RUN " : "STOP ");
  oled.print(ch1On ? "1" : "-");
  oled.print(ch2On ? "2" : "-");
  oled.print(" ");
  oled.print(sps / 1000);
  oled.print("k");
  oled.sendBuffer();
}

void handleSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (cmdBuf.length()) {
        processCmd(cmdBuf);
        cmdBuf = "";
      }
    } else {
      cmdBuf += c;
      if (cmdBuf.length() > 100) cmdBuf = "";
    }
  }
}

void processCmd(const String &cmd) {
  if (cmd == "START") {
    running = true; single = false; frameCnt = 0;
  }
  else if (cmd == "STOP") {
    running = false; single = false;
  }
  else if (cmd == "SINGLE") {
    running = true; single = true; singleIdx = 0; frameCnt = 0;
  }
  else if (cmd.startsWith("RATE:")) {
    sps = cmd.substring(5).toInt();
    if (sps < 100) sps = 100;
    if (sps > 200000) sps = 200000;
  }
  else if (cmd.startsWith("CH1:")) {
    ch1On = (cmd.substring(4).toInt() != 0);
  }
  else if (cmd.startsWith("CH2:")) {
    ch2On = (cmd.substring(4).toInt() != 0);
  }
  else if (cmd.startsWith("SIGFREQ:")) {
    uint32_t f = cmd.substring(8).toInt();
    if (f >= 100 && f <= 40000) {
      genFreq = f;
      ledcAttach(GEN_PIN, genFreq, GEN_RES);
      ledcWrite(GEN_PIN, genDuty);
    }
  }
  else if (cmd.startsWith("SIGDUTY:")) {
    uint8_t d = cmd.substring(8).toInt();
    if (d <= 255) {
      genDuty = d;
      ledcWrite(GEN_PIN, genDuty);
    }
  }
}
