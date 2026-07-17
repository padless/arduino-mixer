/*
 * Arduino Mixer Controller (CD74HC4067 x2 + WS2812) — firmware v0.4.1
 *
 * Button gestures (per channel):
 *   Single tap       - toggle mute (ignored while monitoring active)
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
int slider_ema[6] = {512, 512, 512, 512, 512, 512};
int slider_pending[6] = {-1, -1, -1, -1, -1, -1};
int slider_pending_hits[6] = {0, 0, 0, 0, 0, 0};

bool solo_mute[6] = {false, false, false, false, false, false};
bool latch_listen[6] = {false, false, false, false, false, false};
bool hold_listen[6] = {false, false, false, false, false, false};
bool latch_active = false;
int latch_owner = -1;

bool assign_mode = false;
unsigned long assign_confirm_until = 0;
int assign_confirm_led = -1;
int physical_logical[ACTIVE_BUTTONS] = {6, 0, 1};

#define LOGICAL_MASTER_ID 6
#define LED_ORANGE_R 255
#define LED_ORANGE_G 100

int led_state[ACTIVE_BUTTONS] = {0, 0, 0};
int last_sent_led[ACTIVE_BUTTONS] = {-1, -1, -1};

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
  bool suppress_tap;
  bool ignore_single_tap;
};

ButtonGesture btn_gesture[6];

#define SLIDER_RAW_LO  30
#define SLIDER_RAW_HI  990

int volume_step = 1; /* percent; set by PC via STEP,<n> */
unsigned long slider_lock_until[6] = {0, 0, 0, 0, 0, 0};
unsigned long ignore_buttons_until = 0;

static int quantize_percent(int pct) {
  pct = constrain(pct, 0, 100);
  int step = volume_step;
  if (step < 1) step = 1;
  if (step > 50) step = 50;
  if (step == 1)
    return pct;
  int q = ((pct + step / 2) / step) * step;
  if (q > 100) q = 100;
  return q;
}

static int raw_to_percent(int raw) {
  if (raw <= SLIDER_RAW_LO) return 0;
  if (raw >= SLIDER_RAW_HI) return 100;
  int pct = map(raw, SLIDER_RAW_LO, SLIDER_RAW_HI, 0, 100);
  return quantize_percent(pct);
}

bool anyHoldActive() {
  for (int i = 0; i < ACTIVE_BUTTONS; i++) {
    if (hold_listen[i]) return true;
  }
  return false;
}

bool isMonitoring() {
  return latch_active || anyHoldActive();
}

bool isListenChannel(int phys) {
  if (phys < 0 || phys >= ACTIVE_BUTTONS) return false;
  return latch_listen[phys] || hold_listen[phys];
}

bool isMasterBinding(int phys) {
  if (phys < 0 || phys >= ACTIVE_BUTTONS) return false;
  return physical_logical[phys] == LOGICAL_MASTER_ID;
}

bool isUnassigned(int phys) {
  if (phys < 0 || phys >= ACTIVE_BUTTONS) return true;
  return physical_logical[phys] < 0;
}

bool isAssignConfirmActive(unsigned long now) {
  return assign_confirm_until != 0 && now < assign_confirm_until;
}

void finishAssignMode(int phys) {
  ButtonGesture *g = &btn_gesture[phys];

  assign_mode = false;
  assign_confirm_led = phys;
  assign_confirm_until = millis() + 500;
  g->suppress_tap = true;
  g->click_count = 0;
  g->waiting_multi = false;
  g->hold_active = false;
  Serial.print("A:");
  Serial.println(phys);
  updateWs2812();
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

static int filter_slider_raw(int ch, int raw) {
  slider_ema[ch] = (slider_ema[ch] * 7 + raw) / 8;
  return slider_ema[ch];
}

static void update_slider_volume(int ch, int raw) {
  if (isUnassigned(ch))
    return;

  /* PC is driving this fader — don't fight with the physical pot. */
  if ((long)(millis() - slider_lock_until[ch]) < 0)
    return;

  int filtered = filter_slider_raw(ch, raw);
  int vol = raw_to_percent(filtered);

  if (vol == volumes[ch]) {
    slider_pending[ch] = -1;
    slider_pending_hits[ch] = 0;
    return;
  }

  if (vol != slider_pending[ch]) {
    slider_pending[ch] = vol;
    slider_pending_hits[ch] = 1;
    return;
  }

  slider_pending_hits[ch]++;
  if (slider_pending_hits[ch] < 2)
    return;

  /* Reject only sub-step chatter; one full step must always pass. */
  int dead = volume_step < 1 ? 1 : volume_step;
  if (abs(vol - volumes[ch]) < dead && vol != 0 && vol != 100)
    return;

  volumes[ch] = vol;
  slider_pending[ch] = -1;
  slider_pending_hits[ch] = 0;
  send_volume(ch);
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

void send_led_states_if_changed() {
  bool changed = false;
  for (int i = 0; i < WS2812_COUNT; i++) {
    if (led_state[i] != last_sent_led[i]) {
      changed = true;
      break;
    }
  }
  if (!changed) return;

  Serial.print("LS");
  for (int i = 0; i < WS2812_COUNT; i++) {
    Serial.print(",");
    Serial.print(led_state[i]);
    last_sent_led[i] = led_state[i];
  }
  Serial.println();
}

void updateWs2812() {
#if !ENABLE_WS2812
  return;
#endif

  unsigned long now = millis();
  uint8_t b = WS2812_BRIGHTNESS;

  if (isAssignConfirmActive(now)) {
    for (int i = 0; i < WS2812_COUNT; i++) {
      if (i == assign_confirm_led) {
        led_state[i] = 7;
        pixels.setPixelColor(i, pixels.Color(0, 0, b));
      } else {
        led_state[i] = 0;
        pixels.setPixelColor(i, 0, 0, 0);
      }
    }
    pixels.show();
    send_led_states_if_changed();
    return;
  }

  if (assign_mode) {
    bool blinkOn = ((now / 150) % 2) == 0;
    for (int i = 0; i < WS2812_COUNT; i++) {
      led_state[i] = 6;
      if (blinkOn) {
        pixels.setPixelColor(i, pixels.Color(b / 2, 0, b));
      } else {
        pixels.setPixelColor(i, 0, 0, 0);
      }
    }
    pixels.show();
    send_led_states_if_changed();
    return;
  }

  if (assign_confirm_until != 0 && now >= assign_confirm_until) {
    assign_confirm_until = 0;
    assign_confirm_led = -1;
  }

  bool monitoring = isMonitoring();
  bool blinkOff = ((millis() / 120) % 2) == 0;

  for (int i = 0; i < WS2812_COUNT; i++) {
    if (isUnassigned(i)) {
      led_state[i] = 1;
      pixels.setPixelColor(i, pixels.Color(b, b / 2 + 1, 0));
      continue;
    }
    if (monitoring) {
      if (isMasterBinding(i)) {
        led_state[i] = 2;
        pixels.setPixelColor(i, pixels.Color(0, b, 0));
        continue;
      }
      if (isListenChannel(i)) {
        led_state[i] = 4;
        pixels.setPixelColor(i, pixels.Color(0, b, b));
      } else if (blinkOff) {
        led_state[i] = 5;
        pixels.setPixelColor(i, 0, 0, 0);
      } else {
        led_state[i] = 3;
        pixels.setPixelColor(i, pixels.Color(b, 0, 0));
      }
    } else if ((isMasterBinding(i) ? mutes[i] : solo_mute[i])) {
      led_state[i] = 3;
      pixels.setPixelColor(i, pixels.Color(b, 0, 0));
    } else {
      led_state[i] = 2;
      pixels.setPixelColor(i, pixels.Color(0, b, 0));
    }
  }

  pixels.show();
  send_led_states_if_changed();
}

void applyEffectiveMutes() {
  bool monitoring = isMonitoring();

  if (monitoring) {
    for (int phys = 0; phys < ACTIVE_BUTTONS; phys++) {
      if (isMasterBinding(phys) && mutes[phys]) {
        mutes[phys] = 0;
        send_mute(phys);
      }
    }
  }

  for (int phys = 0; phys < ACTIVE_BUTTONS; phys++) {
    bool should_mute;

    if (isUnassigned(phys))
      continue;

    if (isMasterBinding(phys)) {
      if (monitoring)
        continue;
    } else if (monitoring) {
      should_mute = !isListenChannel(phys);
    } else {
      should_mute = solo_mute[phys];
    }

    if (isMasterBinding(phys))
      continue;

    if (mutes[phys] != (int)should_mute) {
      mutes[phys] = should_mute ? 1 : 0;
      send_mute(phys);
    }
  }

  /* LEDs refresh on the 40ms timer in loop() — avoid pixels.show() on every S. */
}

void clearMonitoringState() {
  latch_active = false;
  latch_owner = -1;
  for (int i = 0; i < 6; i++) {
    latch_listen[i] = false;
    hold_listen[i] = false;
  }
  clearPendingClicks();
}

void clearPendingClicks() {
  for (int i = 0; i < ACTIVE_BUTTONS; i++) {
    btn_gesture[i].click_count = 0;
    btn_gesture[i].waiting_multi = false;
    btn_gesture[i].suppress_tap = false;
    btn_gesture[i].ignore_single_tap = false;
  }
}

void onHoldStart(int phys) {
  if (isMasterBinding(phys)) return;

  clearPendingClicks();
  hold_listen[phys] = true;
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("HOLD start ch=");
  Serial.println(phys);
#endif
}

void onHoldEnd(int phys) {
  hold_listen[phys] = false;
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("HOLD end ch=");
  Serial.println(phys);
#endif
}

void onSingleTap(int phys) {
  if (isMonitoring())
    return;

  if (isMasterBinding(phys)) {
    mutes[phys] = mutes[phys] ? 0 : 1;
    send_mute(phys);
    updateWs2812();
    return;
  }

  solo_mute[phys] = !solo_mute[phys];
  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("TAP mute ch=");
  Serial.print(phys);
  Serial.print(" on=");
  Serial.println(solo_mute[phys]);
#endif
}

void onDoubleTap(int phys) {
  if (isMasterBinding(phys)) return;

  clearPendingClicks();

  if (!latch_active) {
    latch_active = true;
    latch_owner = phys;
    for (int i = 0; i < ACTIVE_BUTTONS; i++) latch_listen[i] = false;
    latch_listen[phys] = true;
  } else if (phys == latch_owner) {
    clearMonitoringState();
  } else {
    latch_owner = phys;
    for (int i = 0; i < ACTIVE_BUTTONS; i++) latch_listen[i] = false;
    latch_listen[phys] = true;
  }

  applyEffectiveMutes();

#if DEBUG_BUTTONS
  Serial.print("DBL monitor ch=");
  Serial.print(phys);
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
  ButtonGesture *g = &btn_gesture[ch];

  if (count <= 0) return;
  if (count == 1) {
    if (isMonitoring() || g->ignore_single_tap) {
      g->ignore_single_tap = false;
      return;
    }
    onSingleTap(ch);
    return;
  }
  if (count == 2) onDoubleTap(ch);
  else onTripleTap();
}

void handleButtons(unsigned long now) {
#if !ENABLE_BUTTONS
  return;
#endif

  if ((long)(now - ignore_buttons_until) < 0)
    return;

  for (int i = 0; i < ACTIVE_BUTTONS; i++) {
    ButtonGesture *g = &btn_gesture[i];
    bool reading = readButton(i);
    int unassigned = isUnassigned(i);

    if (unassigned && !assign_mode) {
      if (g->stable_pressed || g->waiting_multi || g->hold_active || g->click_count > 0) {
        g->stable_pressed = false;
        g->waiting_multi = false;
        g->hold_active = false;
        g->click_count = 0;
        g->suppress_tap = false;
        g->ignore_single_tap = false;
      }
      continue;
    }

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

        if (assign_mode) {
          finishAssignMode(i);
          continue;
        }
      } else {
        if (g->suppress_tap) {
          g->suppress_tap = false;
          g->click_count = 0;
          g->waiting_multi = false;
        } else if (g->hold_active) {
          onHoldEnd(i);
          g->hold_active = false;
        } else {
          g->click_count++;
          g->last_release_ms = now;
          g->waiting_multi = true;
          if (isMonitoring())
            g->ignore_single_tap = true;
        }
        g->stable_pressed = false;
      }
    }

    if (g->stable_pressed && !g->hold_active && !isMasterBinding(i) &&
        (now - g->press_start_ms) >= HOLD_MS) {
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

  if (line.startsWith("B,")) {
    int idx1 = line.indexOf(',');
    int idx2 = line.indexOf(',', idx1 + 1);
    if (idx1 >= 0 && idx2 >= 0) {
      int phys = line.substring(idx1 + 1, idx2).toInt();
      int logical = line.substring(idx2 + 1).toInt();
      if (phys >= 0 && phys < ACTIVE_BUTTONS) {
        physical_logical[phys] = logical;
        hold_listen[phys] = false;
        latch_listen[phys] = false;
        if (logical < 0) {
          solo_mute[phys] = false;
          mutes[phys] = 0;
        } else if (logical != LOGICAL_MASTER_ID) {
          solo_mute[phys] = false;
        }
        updateWs2812();
      }
    }
    return;
  }

  if (line == "ASSIGN") {
    assign_mode = true;
    assign_confirm_until = 0;
    assign_confirm_led = -1;
    clearMonitoringState();
    updateWs2812();
    return;
  }

  if (line == "ASSIGN,OFF") {
    assign_mode = false;
    updateWs2812();
    return;
  }

  if (line.startsWith("STEP,")) {
    int s = line.substring(5).toInt();
    if (s >= 1 && s <= 50)
      volume_step = s;
    return;
  }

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
      last_sent[ch] = volumes[ch];
      slider_lock_until[ch] = millis() + 280;
      ignore_buttons_until = millis() + 60;

      bool want_mute = mute != 0;
      if (isMasterBinding(ch)) {
        if (mutes[ch] != (int)want_mute) {
          mutes[ch] = want_mute ? 1 : 0;
          send_mute(ch);
        }
      } else if (solo_mute[ch] != want_mute) {
        solo_mute[ch] = want_mute;
        applyEffectiveMutes();
      }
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
    for (int i = 0; i < ACTIVE_BUTTONS; i++)
      last_sent_led[i] = -1;
    applyEffectiveMutes();
    updateWs2812();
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

  if (now - last_read_ms >= 8) {
    last_read_ms = now;
    for (int i = 0; i < ACTIVE_SLIDERS; i++) {
      int raw = readSlider(i);
      update_slider_volume(i, raw);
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
