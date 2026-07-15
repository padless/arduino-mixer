/*
 * Arduino Mixer Controller (CD74HC4067 x2 + WS2812)
 *
 * Button gestures (per channel):
 *   Single tap       - toggle mute (solid red LED)
 *   Hold             - temp monitoring until release (this ch cyan, others blink red)
 *   Double tap       - latch monitoring until double tap again (same visuals)
 *   Triple tap       - unmute all channels, exit monitoring
 *
 * During any monitoring, holding another channel adds it to the listen set.
 *
 * Hardware:
 *   MUX1 (SIG = A0): C0-C5 sliders
 *   MUX2 (SIG = A1): C0-C5 mute buttons
 *   WS2812 chain on D6
 */

#include <Adafruit_NeoPixel.h>

#define ENABLE_WS2812 1
#define WS2812_PIN 6
#define WS2812_COUNT 3
#define WS2812_BRIGHTNESS 20

#define ACTIVE_SLIDERS 3
#define ACTIVE_BUTTONS 3
#define ENABLE_BUTTONS 1
#define DEBUG_BUTTONS 0

#define HOLD_MS 140
#define MULTI_CLICK_MS 160
#define BTN_DEBOUNCE_MS 16

const int MUX_S0 = 2;
const int MUX_S1 = 3;
const int MUX_S2 = 4;
const int MUX_S3 = 5;
const int SIG_MUX1 = A0;
const int SIG_MUX2 = A1;

const int SLIDER_CH = 0;
const int BTN_CH = 0;

Adafruit_NeoPixel pixels(WS2812_COUNT, WS2812_PIN, NEO_GRB + NEO_KHZ800);

int volumes[6] = {75, 75, 75, 75, 75, 75};
int mutes[6] = {0, 0, 0, 0, 0, 0};
int last_sent[6] = {-1, -1, -1, -1, -1, -1};
int last_sent_mute[6] = {-1, -1, -1, -1, -1, -1};

bool solo_mute[6] = {false, false, false, false, false, false};
bool latch_listen[6] = {false, false, false, false, false, false};
bool hold_listen[6] = {false, false, false, false, false, false};
bool latch_active = false;
int latch_owner = -1;

unsigned long last_read_ms = 0;
unsigned long last_led_ms = 0;
unsigned long last_btn_diag_ms = 0;

struct ButtonGesture {
  bool stable_pressed;
  bool reading;
  unsigned long debounce_ms;
  unsigned long press_start_ms;
  bool hold_active;
  int click_count;
  unsigned long last_release_ms;
  bool waiting_multi;
};

ButtonGesture btn_gesture[6];

static int quantize_even_percent(int pct) {
  pct = constrain(pct, 0, 100);
  pct = ((pct + 1) / 2) * 2;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

static int raw_to_percent(int raw) {
  if (raw <= 8) return 0;
  if (raw >= 1015) return 100;
  int pct = map(raw, 0, 1023, 0, 100);
  return quantize_even_percent(pct);
}

bool anyHoldActive() {
  for (int i = 0; i < 6; i++) {
    if (hold_listen[i]) return true;
  }
  return false;
}

bool isMonitoring() {
  return latch_active || anyHoldActive();
}

bool isListenChannel(int ch) {
  if (ch < 0 || ch >= 6) return false;
  return latch_listen[ch] || hold_listen[ch];
}

void selectChannel(int ch) {
  digitalWrite(MUX_S0, ch & 1);
  digitalWrite(MUX_S1, (ch >> 1) & 1);
  digitalWrite(MUX_S2, (ch >> 2) & 1);
  digitalWrite(MUX_S3, (ch >> 3) & 1);
  delayMicroseconds(20);
}

void releaseMuxSignals() {
  pinMode(SIG_MUX1, INPUT);
  pinMode(SIG_MUX2, INPUT);
}

int readSlider(int ch) {
  long sum = 0;

  selectChannel(SLIDER_CH + ch);
  pinMode(SIG_MUX1, INPUT);
  (void)analogRead(SIG_MUX1);

  for (int i = 0; i < 4; i++) {
    sum += analogRead(SIG_MUX1);
    delayMicroseconds(40);
  }

  return (int)(sum / 4);
}

int readButtonRaw(int ch) {
  selectChannel(BTN_CH + ch);
  pinMode(SIG_MUX2, INPUT);
  delayMicroseconds(20);
  return digitalRead(SIG_MUX2);
}

bool readButton(int ch) {
  selectChannel(BTN_CH + ch);
  pinMode(SIG_MUX2, INPUT);
  delayMicroseconds(40);
  return digitalRead(SIG_MUX2) == LOW;
}

void send_mute(int ch) {
  if (ch < 0 || ch > 5) return;
  if (last_sent_mute[ch] == mutes[ch]) return;
  last_sent_mute[ch] = mutes[ch];
  Serial.print("M");
  Serial.print(ch);
  Serial.print(":");
  Serial.println(mutes[ch]);
}

void send_volume(int ch) {
  if (ch < 0 || ch > 5) return;
  if (last_sent[ch] == volumes[ch]) return;
  last_sent[ch] = volumes[ch];
  Serial.print("V");
  Serial.print(ch);
  Serial.print(":");
  Serial.println(volumes[ch]);
}

void updateWs2812() {
#if !ENABLE_WS2812
  return;
#endif

  bool monitoring = isMonitoring();
  bool blinkOff = ((millis() / 120) % 2) == 0;
  uint8_t b = WS2812_BRIGHTNESS;

  for (int i = 0; i < WS2812_COUNT; i++) {
    if (monitoring) {
      if (isListenChannel(i)) {
        pixels.setPixelColor(i, pixels.Color(0, b, b));
      } else if (blinkOff) {
        pixels.setPixelColor(i, 0, 0, 0);
      } else {
        pixels.setPixelColor(i, pixels.Color(b, 0, 0));
      }
    } else if (solo_mute[i]) {
      pixels.setPixelColor(i, pixels.Color(b, 0, 0));
    } else {
      pixels.setPixelColor(i, pixels.Color(0, b, 0));
    }
  }

  pixels.show();
}

void applyEffectiveMutes() {
  bool monitoring = isMonitoring();

  for (int i = 0; i < 6; i++) {
    bool should_mute;
    if (monitoring) {
      should_mute = !isListenChannel(i);
    } else {
      should_mute = solo_mute[i];
    }

    if (mutes[i] != (int)should_mute) {
      mutes[i] = should_mute ? 1 : 0;
      send_mute(i);
    }
  }

  updateWs2812();
}

void clearMonitoringState() {
  latch_active = false;
  latch_owner = -1;
  for (int i = 0; i < 6; i++) {
    latch_listen[i] = false;
    hold_listen[i] = false;
  }
}

void onHoldStart(int ch) {
  hold_listen[ch] = true;
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("HOLD start ch=");
  Serial.println(ch);
#endif
}

void onHoldEnd(int ch) {
  hold_listen[ch] = false;
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("HOLD end ch=");
  Serial.println(ch);
#endif
}

void onSingleTap(int ch) {
  solo_mute[ch] = !solo_mute[ch];
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("TAP mute ch=");
  Serial.print(ch);
  Serial.print(" on=");
  Serial.println(solo_mute[ch]);
#endif
}

void onDoubleTap(int ch) {
  if (!latch_active) {
    latch_active = true;
    latch_owner = ch;
    for (int i = 0; i < 6; i++) latch_listen[i] = false;
    latch_listen[ch] = true;
  } else if (ch == latch_owner) {
    clearMonitoringState();
  } else {
    latch_owner = ch;
    for (int i = 0; i < 6; i++) latch_listen[i] = false;
    latch_listen[ch] = true;
  }

  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("DBL monitor ch=");
  Serial.print(ch);
  Serial.print(" latch=");
  Serial.println(latch_active);
#endif
}

void onTripleTap() {
  for (int i = 0; i < 6; i++) solo_mute[i] = false;
  clearMonitoringState();
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.println("TRIP unmute all");
#endif
}

void processMultiClick(int ch, int count) {
  if (count <= 0) return;
  if (count == 1) onSingleTap(ch);
  else if (count == 2) onDoubleTap(ch);
  else onTripleTap();
}

void handleButtons(unsigned long now) {
#if !ENABLE_BUTTONS
  return;
#endif

  for (int i = 0; i < ACTIVE_BUTTONS; i++) {
    ButtonGesture *g = &btn_gesture[i];
    bool reading = readButton(i);

    if (reading != g->reading) {
      g->debounce_ms = now;
      g->reading = reading;
    }

    if ((now - g->debounce_ms) < BTN_DEBOUNCE_MS) {
      continue;
    }

    if (reading != g->stable_pressed) {
      if (reading) {
        g->stable_pressed = true;
        g->press_start_ms = now;
        g->hold_active = false;
      } else {
        if (g->hold_active) {
          onHoldEnd(i);
          g->hold_active = false;
        } else {
          g->click_count++;
          g->last_release_ms = now;
          g->waiting_multi = true;
        }
        g->stable_pressed = false;
      }
    }

    if (g->stable_pressed && !g->hold_active && (now - g->press_start_ms) >= HOLD_MS) {
      g->hold_active = true;
      g->waiting_multi = false;
      g->click_count = 0;
      onHoldStart(i);
    }

    if (g->waiting_multi && !g->stable_pressed &&
        (now - g->last_release_ms) >= MULTI_CLICK_MS) {
      processMultiClick(i, g->click_count);
      g->click_count = 0;
      g->waiting_multi = false;
    }
  }

#if DEBUG_BUTTONS
  if (now - last_btn_diag_ms >= 500) {
    last_btn_diag_ms = now;
    Serial.print("BTN");
    for (int i = 0; i < ACTIVE_BUTTONS; i++) {
      Serial.print(" C");
      Serial.print(i);
      Serial.print('=');
      Serial.print(readButtonRaw(i) == LOW ? 'L' : 'H');
    }
    Serial.println();
  }
#endif
}

void parse_line(String line) {
  line.trim();
  if (line.length() < 3) return;

  if (line.startsWith("S,")) {
    int ch = -1, vol = 0, mute = 0;
    int idx1 = line.indexOf(',');
    int idx2 = line.indexOf(',', idx1 + 1);
    int idx3 = line.indexOf(',', idx2 + 1);
    if (idx1 < 0 || idx2 < 0 || idx3 < 0) return;

    ch = line.substring(idx1 + 1, idx2).toInt();
    vol = line.substring(idx2 + 1, idx3).toInt();
    mute = line.substring(idx3 + 1).toInt();

    if (ch >= 0 && ch < 6) {
      volumes[ch] = constrain(vol, 0, 100);
      solo_mute[ch] = mute ? true : false;
      last_sent[ch] = -1;
      last_sent_mute[ch] = -1;
      applyEffectiveMutes();
    }
    return;
  }

  if (line == "HELLO") {
    Serial.println("READY");
    for (int i = 0; i < 6; i++) {
      last_sent[i] = -1;
      last_sent_mute[i] = -1;
      send_volume(i);
    }
    applyEffectiveMutes();
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(MUX_S0, OUTPUT);
  pinMode(MUX_S1, OUTPUT);
  pinMode(MUX_S2, OUTPUT);
  pinMode(MUX_S3, OUTPUT);
  releaseMuxSignals();

#if ENABLE_WS2812
  pixels.begin();
  pixels.setBrightness(255);
  pixels.clear();
  pixels.show();
#endif

  applyEffectiveMutes();
  delay(500);
  Serial.println("READY");
}

void loop() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    parse_line(line);
  }

  unsigned long now = millis();

  if (now - last_read_ms >= 12) {
    last_read_ms = now;
    for (int i = 0; i < ACTIVE_SLIDERS; i++) {
      int raw = readSlider(i);
      int vol = raw_to_percent(raw);
      if (abs(vol - volumes[i]) >= 2) {
        volumes[i] = vol;
        send_volume(i);
      }
    }

    handleButtons(now);
  }

#if ENABLE_WS2812
  if (now - last_led_ms >= 40) {
    last_led_ms = now;
    updateWs2812();
  }
#endif
}
