// FSO loopback over IR: phase-locked TX+RX on one Arduino Uno
// TX: IR LED anode via 220 ohm -> D3 (hardware PWM, 38 kHz carrier)
// RX: VS1838B OUT -> D2, VCC -> 5V, GND -> GND

const uint8_t  IR_TX_PIN     = 3;
const uint8_t  IR_RX_PIN     = 2;
const uint16_t BIT_PERIOD_US = 450;   // 500 us = 2000 bps. Start here.

// -----------------------------------------------------------------------------
// 38 kHz carrier generation on D3 using Timer2 hardware PWM.
// -----------------------------------------------------------------------------
void setup_38khz_on_pin3() {
  pinMode(IR_TX_PIN, OUTPUT);
  TCCR2A = (1 << COM2B1) | (1 << WGM21) | (1 << WGM20);  // fast PWM, clear on compare
  TCCR2B = (1 << WGM22)  | (1 << CS20);                  // mode 7, prescaler 1
  OCR2A  = 210;   // TOP -> 16 MHz / 211 = ~37.9 kHz
  OCR2B  = 104;   // ~50% duty cycle
}

inline void carrier_on()  { TCCR2A |= (1 << COM2B1); }
inline void carrier_off() { TCCR2A &= ~(1 << COM2B1); digitalWrite(IR_TX_PIN, LOW); }

// -----------------------------------------------------------------------------
// Transmit one byte with loopback. For each bit in the UART-style frame, gate
// the 38 kHz carrier, wait half a bit period for the VS1838B to respond,
// sample its output, wait the other half, then move to the next bit.
//
// Framing:  1 start bit (MARK=carrier ON) + 8 data bits LSB first + 1 stop bit (SPACE=off)
// VS1838B:  output LOW  = carrier present (logical 1)
//           output HIGH = carrier absent  (logical 0)
// -----------------------------------------------------------------------------
uint8_t send_and_receive(uint8_t tx_byte, bool* framing_error) {
  uint16_t frame = 0;
  frame |= 1;                            // start bit = 1 (carrier on)
  frame |= ((uint16_t)tx_byte) << 1;     // 8 data bits
  // stop bit at position 9 stays 0 (carrier off)

  uint8_t rx_byte = 0;
  bool stop_ok = false;

  for (uint8_t i = 0; i < 10; i++) {
    bool tx_bit = (frame >> i) & 1;
    if (tx_bit) carrier_on();
    else        carrier_off();

    delayMicroseconds(BIT_PERIOD_US / 2);
    // VS1838B is active-low: LOW means carrier detected => logical 1.
    bool rx_bit = (digitalRead(IR_RX_PIN) == LOW);
    delayMicroseconds(BIT_PERIOD_US / 2);

    if (i == 0) {
      // start bit: should be 1, we don't hard-fail on it
    } else if (i <= 8) {
      if (rx_bit) rx_byte |= (1 << (i - 1));
    } else {
      // stop bit: should be 0
      stop_ok = !rx_bit;
    }
  }

  carrier_off();
  *framing_error = !stop_ok;
  return rx_byte;
}

// -----------------------------------------------------------------------------
void setup() {
  pinMode(IR_RX_PIN, INPUT);
  Serial.begin(115200);
  while (!Serial) {}

  setup_38khz_on_pin3();
  carrier_off();

  Serial.println(F("\n--- FSO loopback over IR ---"));
  Serial.print(F("Bit period: ")); Serial.print(BIT_PERIOD_US); Serial.println(F(" us"));
  Serial.print(F("Bit rate:   ")); Serial.print(1000000UL / BIT_PERIOD_US); Serial.println(F(" bps"));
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