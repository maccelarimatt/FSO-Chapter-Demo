// FSO loopback, simplified: phase-locked TX+RX in one loop
// Pins: LED anode via 220 ohm -> D12
//       LDR/10k divider junction -> A0

const uint8_t  LED_PIN       = 12;
const uint8_t  LDR_PIN       = A0;
const uint16_t BIT_PERIOD_US = 8;   // 1000 us = 1 kbps. Increase if unreliable.
const uint16_t CAL_CYCLES    = 200;

int threshold = 512;

// -----------------------------------------------------------------------------
// Calibration: modulate at the operating rate and measure the dynamic delta.
// -----------------------------------------------------------------------------
void calibrate() {
  long on_sum = 0, off_sum = 0;
  for (uint16_t i = 0; i < CAL_CYCLES; i++) {
    digitalWrite(LED_PIN, HIGH);
    delayMicroseconds(BIT_PERIOD_US);
    on_sum += analogRead(LDR_PIN);
    digitalWrite(LED_PIN, LOW);
    delayMicroseconds(BIT_PERIOD_US);
    off_sum += analogRead(LDR_PIN);
  }
  digitalWrite(LED_PIN, LOW);
  int on_avg  = on_sum  / CAL_CYCLES;
  int off_avg = off_sum / CAL_CYCLES;
  threshold = (on_avg + off_avg) / 2;

  Serial.print(F("Dyn ON="));   Serial.print(on_avg);
  Serial.print(F("  Dyn OFF=")); Serial.print(off_avg);
  Serial.print(F("  Delta="));   Serial.print(on_avg - off_avg);
  Serial.print(F("  Threshold=")); Serial.println(threshold);
}

// -----------------------------------------------------------------------------
// Transmit one byte with loopback: for each of 10 bits (start + 8 data + stop),
// drive the LED and sample the LDR in the middle of the same bit period.
// Returns the decoded byte and sets framing_error true if the stop bit was wrong.
// -----------------------------------------------------------------------------
uint8_t send_and_receive(uint8_t tx_byte, bool* framing_error) {
  uint16_t frame = 0;
  frame |= 1;
  frame |= ((uint16_t)tx_byte) << 1;

  uint8_t rx_byte = 0;
  bool stop_ok = false;
  int  samples[10];   // raw ADC for each bit position

  for (uint8_t i = 0; i < 10; i++) {
    bool tx_bit = (frame >> i) & 1;
    digitalWrite(LED_PIN, tx_bit ? HIGH : LOW);
    delayMicroseconds(BIT_PERIOD_US / 2);
    int raw = analogRead(LDR_PIN);
    samples[i] = raw;
    bool rx_bit = raw > threshold;
    delayMicroseconds(BIT_PERIOD_US / 2);

    if (i == 0) {
      // start bit
    } else if (i <= 8) {
      if (rx_bit) rx_byte |= (1 << (i - 1));
    } else {
      stop_ok = !rx_bit;
    }
  }

  digitalWrite(LED_PIN, LOW);

  // Dump the raw samples and the intended pattern.
  Serial.print(F("  [frame bits: "));
  for (uint8_t i = 0; i < 10; i++) {
    bool tx_bit = (frame >> i) & 1;
    Serial.print(tx_bit ? '1' : '0');
  }
  Serial.print(F(" | samples: "));
  for (uint8_t i = 0; i < 10; i++) {
    Serial.print(samples[i]);
    Serial.print(' ');
  }
  Serial.print(F("| threshold="));
  Serial.print(threshold);
  Serial.println(F("]"));

  *framing_error = !stop_ok;
  return rx_byte;
}

// -----------------------------------------------------------------------------
void setup() {
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  Serial.begin(115200);
  while (!Serial) {}

  // Speed up the ADC: prescaler 16 -> 1 MHz ADC clock -> ~13 us per conversion.
  // Resolution degrades to ~8 bits effective, which is more than enough here.
  ADCSRA = (ADCSRA & 0xF8) | 0x04;

  Serial.println(F("\n--- FSO loopback (phase-locked) ---"));
  Serial.print(F("Bit period: ")); Serial.print(BIT_PERIOD_US); Serial.println(F(" us"));
  Serial.print(F("Bit rate:   ")); Serial.print(1000000UL / BIT_PERIOD_US); Serial.println(F(" bps"));

  calibrate();
  Serial.println(F("Ready. Type characters in the Serial Monitor."));
}

void loop() {
  if (Serial.available()) {
    uint8_t c = Serial.read();
    bool framing_err;
    uint8_t rx = send_and_receive(c, &framing_err);

    Serial.print(F("TX: 0x")); Serial.print(c, HEX);
    Serial.print(F(" ('"));    Serial.write(c);
    Serial.print(F("')  RX: 0x")); Serial.print(rx, HEX);
    Serial.print(F(" ('"));    Serial.write(rx);
    Serial.print(F("')"));
    if (framing_err) Serial.print(F(" [FRAMING ERR]"));
    if (c != rx)     Serial.print(F(" [DATA MISMATCH]"));
    Serial.println();
  }
}