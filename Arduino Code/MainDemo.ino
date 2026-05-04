// FSO demo: dual-channel (Visible Laser + IR LED) with BPW34 detectors,
// 4-button UI, I2C 1602 LCD, battery-powered. One Arduino Uno.

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// -----------------------------------------------------------------------------
// Pin assignments
// -----------------------------------------------------------------------------
const uint8_t PIN_LASER     = A2;    // SYD1230 via 220 ohm
const uint8_t PIN_IR_LED    = 3;    // IR LED via 220 ohm (PWM for 38 kHz if used)
const uint8_t PIN_BPW_VL    = A1;   // BPW34 #1, visible channel
const uint8_t PIN_BPW_IR    = A0;   // BPW34 #2, IR channel
const uint8_t PIN_BTN_MODE  = 4;    // toggle VL / IR
const uint8_t PIN_BTN_CAL   = 5;    // recalibrate
const uint8_t PIN_BTN_FAST  = 6;    // fast burst
const uint8_t PIN_BTN_SLOW  = 7;    // slow "HELLO WITS"
const uint8_t PIN_STATUS    = 13;   // onboard LED

// -----------------------------------------------------------------------------
// Channel state
// -----------------------------------------------------------------------------
enum Channel { CH_VL, CH_IR };
Channel active_channel = CH_VL;

struct ChannelState {
  uint8_t tx_pin;
  uint8_t rx_pin;
  uint16_t bit_period_us;
  int threshold;
  int last_delta;
};

ChannelState ch_vl = { PIN_LASER,  PIN_BPW_VL, 50,   512, 0 };  // 50 us = 20 kbps
ChannelState ch_ir = { PIN_IR_LED, PIN_BPW_IR, 500,  512, 0 };  // 500 us = 2 kbps

inline ChannelState& current_ch() {
  return (active_channel == CH_VL) ? ch_vl : ch_ir;
}

// -----------------------------------------------------------------------------
// LCD
// -----------------------------------------------------------------------------
LiquidCrystal_I2C lcd(0x27, 16, 2);

// Rolling RX display buffer (bottom line)
char rx_window[17] = "                ";  // 16 spaces + null

void rx_window_push(char c) {
  // Shift left, append new char
  for (uint8_t i = 0; i < 15; i++) rx_window[i] = rx_window[i+1];
  rx_window[15] = (c >= 32 && c <= 126) ? c : '.';  // print printable, dot otherwise
  rx_window[16] = 0;
}

// Top line: "VL  BER:xx.x%" or "IR  BER:xx.x%"
void lcd_update_top(float ber_pct) {
  lcd.setCursor(0, 0);
  lcd.print((active_channel == CH_VL) ? "VL " : "IR ");
  lcd.print(" BER:");
  if (ber_pct < 0) {
    lcd.print("--.- %   ");
  } else {
    if (ber_pct < 10)  lcd.print(' ');
    lcd.print(ber_pct, 1);
    lcd.print("%   ");
  }
}

void lcd_update_bottom() {
  lcd.setCursor(0, 1);
  lcd.print(rx_window);
}

void lcd_status(const char* msg) {
  lcd.setCursor(0, 1);
  lcd.print("                ");
  lcd.setCursor(0, 1);
  lcd.print(msg);
}

// -----------------------------------------------------------------------------
// Physical-layer primitives, dispatched by channel
// -----------------------------------------------------------------------------
inline void emitter_on(ChannelState& ch) {
  digitalWrite(ch.tx_pin, HIGH);
}

inline void emitter_off(ChannelState& ch) {
  digitalWrite(ch.tx_pin, LOW);
}

inline bool detector_high(ChannelState& ch) {
  return analogRead(ch.rx_pin) > ch.threshold;
}

// -----------------------------------------------------------------------------
// Calibration: modulate at the channel's bit rate, measure dynamic swing,
// set threshold at the midpoint.
// -----------------------------------------------------------------------------
void calibrate_channel(ChannelState& ch) {
  lcd_status("Calibrating...");

  long on_sum = 0, off_sum = 0;
  const int N = 200;
  for (int i = 0; i < N; i++) {
    emitter_on(ch);
    delayMicroseconds(ch.bit_period_us);
    on_sum += analogRead(ch.rx_pin);
    emitter_off(ch);
    delayMicroseconds(ch.bit_period_us);
    off_sum += analogRead(ch.rx_pin);
  }
  emitter_off(ch);

  int on_avg  = on_sum / N;
  int off_avg = off_sum / N;
  ch.threshold = (on_avg + off_avg) / 2;
  ch.last_delta = on_avg - off_avg;

  // Report on LCD briefly
  char buf[17];
  snprintf(buf, sizeof(buf), "Delta=%d", ch.last_delta);
  lcd_status(buf);
  delay(1000);

  Serial.print(F("Calibrated ")); Serial.print(active_channel == CH_VL ? "VL" : "IR");
  Serial.print(F("  ON="));   Serial.print(on_avg);
  Serial.print(F("  OFF=")); Serial.print(off_avg);
  Serial.print(F("  Delta=")); Serial.print(ch.last_delta);
  Serial.print(F("  Threshold=")); Serial.println(ch.threshold);
}

// -----------------------------------------------------------------------------
// Send one byte with phase-locked loopback. Returns the decoded byte,
// sets framing_error if stop bit was wrong.
// -----------------------------------------------------------------------------
uint8_t send_and_receive(ChannelState& ch, uint8_t tx_byte, bool* framing_error) {
  uint16_t frame = 0;
  frame |= 1;                          // start bit
  frame |= ((uint16_t)tx_byte) << 1;   // data bits

  uint8_t rx_byte = 0;
  bool stop_ok = false;

  for (uint8_t i = 0; i < 10; i++) {
    bool tx_bit = (frame >> i) & 1;
    if (tx_bit) emitter_on(ch);
    else        emitter_off(ch);

    delayMicroseconds(ch.bit_period_us / 2);
    bool rx_bit = detector_high(ch);
    delayMicroseconds(ch.bit_period_us / 2);

    if (i == 0) {
      // start
    } else if (i <= 8) {
      if (rx_bit) rx_byte |= (1 << (i - 1));
    } else {
      stop_ok = !rx_bit;
    }
  }
  emitter_off(ch);

  *framing_error = !stop_ok;
  return rx_byte;
}

// -----------------------------------------------------------------------------
// Send a string, count errors, update LCD rolling window.
// -----------------------------------------------------------------------------
void send_string(const char* msg, uint16_t bit_period_override_us, float* ber_out) {
  ChannelState& ch = current_ch();
  uint16_t saved_period = ch.bit_period_us;
  if (bit_period_override_us > 0) ch.bit_period_us = bit_period_override_us;

  digitalWrite(PIN_STATUS, HIGH);

  uint16_t total_bits  = 0;
  uint16_t error_bits  = 0;

  for (const char* p = msg; *p; p++) {
    bool framing_err;
    uint8_t tx = (uint8_t)*p;
    uint8_t rx = send_and_receive(ch, tx, &framing_err);

    // Count bit errors by XOR + popcount
    uint8_t x = tx ^ rx;
    while (x) { error_bits += (x & 1); x >>= 1; }
    total_bits += 8;

    rx_window_push((char)rx);
    lcd_update_bottom();
  }

  digitalWrite(PIN_STATUS, LOW);
  ch.bit_period_us = saved_period;

  float ber_pct = 100.0f * (float)error_bits / (float)total_bits;
  *ber_out = ber_pct;
  Serial.print(F("Sent ")); Serial.print(strlen(msg));
  Serial.print(F(" chars. Bit errors: ")); Serial.print(error_bits);
  Serial.print(F("/")); Serial.print(total_bits);
  Serial.print(F(" ("));  Serial.print(ber_pct, 2); Serial.println(F("%)"));
}

// -----------------------------------------------------------------------------
// Button handling with debounce
// -----------------------------------------------------------------------------
const uint8_t BUTTON_PINS[] = { PIN_BTN_MODE, PIN_BTN_CAL, PIN_BTN_FAST, PIN_BTN_SLOW };
const uint8_t N_BUTTONS = 4;
bool btn_last[N_BUTTONS] = { HIGH, HIGH, HIGH, HIGH };
unsigned long btn_last_change[N_BUTTONS] = { 0, 0, 0, 0 };
const unsigned long DEBOUNCE_MS = 30;

// Returns the index of a button that was just pressed (HIGH->LOW), or 255 if none.
uint8_t poll_buttons() {
  unsigned long now = millis();
  for (uint8_t i = 0; i < N_BUTTONS; i++) {
    bool s = digitalRead(BUTTON_PINS[i]);
    if (s != btn_last[i] && (now - btn_last_change[i]) > DEBOUNCE_MS) {
      btn_last[i] = s;
      btn_last_change[i] = now;
      if (s == LOW) return i;  // pressed (pullup -> LOW when pressed)
    }
  }
  return 255;
}

// -----------------------------------------------------------------------------
// Setup and main loop
// -----------------------------------------------------------------------------
float current_ber = -1;  // -1 = not yet measured

void setup() {
  pinMode(PIN_LASER,    OUTPUT);
  pinMode(PIN_IR_LED,   OUTPUT);
  pinMode(PIN_STATUS,   OUTPUT);
  digitalWrite(PIN_LASER,  LOW);
  digitalWrite(PIN_IR_LED, LOW);

  for (uint8_t i = 0; i < N_BUTTONS; i++) pinMode(BUTTON_PINS[i], INPUT_PULLUP);

  // Speed up ADC: prescaler 16 -> 1 MHz ADC clock -> ~13 us per conversion
  ADCSRA = (ADCSRA & 0xF8) | 0x04;

  Serial.begin(115200);

  Wire.begin();
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Wits OCLab FSO");
  lcd.setCursor(0, 1);
  lcd.print("Calibrating...");

  calibrate_channel(ch_vl);
  calibrate_channel(ch_ir);

  active_channel = CH_VL;
  lcd.clear();
  lcd_update_top(current_ber);
  lcd_update_bottom();

  Serial.println(F("Ready."));
}

void loop() {
  uint8_t b = poll_buttons();
  if (b == 255) return;

  switch (b) {
    case 0:  // toggle channel
      active_channel = (active_channel == CH_VL) ? CH_IR : CH_VL;
      current_ber = -1;
      lcd_update_top(current_ber);
      break;

    case 1:  // recalibrate current channel
      calibrate_channel(current_ch());
      lcd_update_top(current_ber);
      lcd_update_bottom();
      break;

    case 2:  // fast burst
      lcd_status("Fast burst...");
      send_string("Hello from Wits OCLab - Free Space Optics demo - ",
                  0, &current_ber);
      lcd_update_top(current_ber);
      delay(500);
      lcd_update_bottom();
      break;

    case 3:  // slow HELLO WITS at 50 bps (20 ms per bit)
      lcd_status("Slow send...");
      send_string("HELLO WITS ", 20000, &current_ber);
      lcd_update_top(current_ber);
      delay(500);
      lcd_update_bottom();
      break;
  }
}