#include <Wire.h>

// Seeeduino V4.x (ATmega328P), active-high LED on D2.
constexpr uint8_t ledPin = 2;
volatile uint16_t analogValue;

void receiveCommand(int count) {
    if (count != 2) {
        while (Wire.available()) {
            Wire.read();
        }
        return;
    }
    const int pin = Wire.read();
    const int level = Wire.read();
    if (pin == ledPin && (level == 0 || level == 1)) {
        digitalWrite(ledPin, level ? HIGH : LOW);
    }
}

void sendInputs() {
    const uint16_t a0 = analogValue;
    const uint8_t data[] = {static_cast<uint8_t>(digitalRead(ledPin)), highByte(a0), lowByte(a0)};
    Wire.write(data, sizeof(data));
}

void setup() {
    digitalWrite(ledPin, LOW);
    pinMode(ledPin, OUTPUT);
    analogValue = analogRead(A0);
    Wire.begin(0x08);
    Wire.onReceive(receiveCommand);
    Wire.onRequest(sendInputs);
}

void loop() {
    const uint16_t a0 = analogRead(A0);
    noInterrupts();
    analogValue = a0;
    interrupts();
    delay(10);
}
