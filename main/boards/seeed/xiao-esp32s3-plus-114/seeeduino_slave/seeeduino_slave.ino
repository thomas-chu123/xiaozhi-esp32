#include <Wire.h>

// Seeeduino V4.x (ATmega328P), active-high LED on D2.
constexpr uint8_t ledPin = 2;
constexpr uint8_t dhtPin = 3;
volatile uint16_t analogValue;
volatile uint16_t ambientSum, objectSum;

// Keep AVcc reference for A0. Discard the first conversion after switching channels.
uint16_t sampleChannel(uint8_t pin) {
    analogRead(pin);
    uint16_t sum = 0;
    for (uint8_t i = 0; i < 16; ++i) {
        sum += analogRead(pin);
    }
    return sum;
}
// Status marker followed by the five DHT11 bytes, including checksum.
volatile uint8_t climate[6];

bool readDht11(uint8_t* raw) {
    if (digitalRead(dhtPin) == LOW) {
        Serial.print(F("DHT11: D"));
        Serial.print(dhtPin);
        Serial.println(F(" stuck low"));
        return false;
    }
    digitalWrite(dhtPin, LOW);
    pinMode(dhtPin, OUTPUT);
    delay(20);
    pinMode(dhtPin, INPUT_PULLUP);

    // Wait for the sensor to pull low before measuring its 80 us high response.
    // Leave interrupts enabled so Wire can still service the XIAO.
    const unsigned long start = micros();
    while (digitalRead(dhtPin) == HIGH) {
        if (micros() - start > 120) {
            Serial.print(F("DHT11: no response on D"));
            Serial.println(dhtPin);
            return false;
        }
    }
    const unsigned long response = pulseIn(dhtPin, HIGH, 250);
    if (response < 55 || response > 110) {
        Serial.print(F("DHT11: response us="));
        Serial.println(response);
        return false;
    }
    for (uint8_t bit = 0; bit < 40; ++bit) {
        const unsigned long width = pulseIn(dhtPin, HIGH, 200);
        if (width < 10 || width > 100) {
            Serial.print(F("DHT11: invalid bit "));
            Serial.println(bit);
            return false;
        }
        // A zero lasts about 26 us, a one about 70 us.
        raw[bit / 8] = (raw[bit / 8] << 1) | (width > 45);
    }
    Serial.print(F("DHT11 bytes:"));
    for (uint8_t i = 0; i < 5; ++i) {
        Serial.print(' ');
        Serial.print(raw[i]);
    }
    Serial.println();
    return static_cast<uint8_t>(raw[0] + raw[1] + raw[2] + raw[3]) == raw[4];
}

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
    uint8_t data[14] = {static_cast<uint8_t>(digitalRead(ledPin)), highByte(a0), lowByte(a0)};
    for (uint8_t i = 0; i < sizeof(climate); ++i) {
        data[3 + i] = climate[i];
    }
    data[9] = 0xA2;
    data[10] = highByte(ambientSum);
    data[11] = lowByte(ambientSum);
    data[12] = highByte(objectSum);
    data[13] = lowByte(objectSum);
    Wire.write(data, sizeof(data));
}

void setup() {
    Serial.begin(115200);
    digitalWrite(ledPin, LOW);
    pinMode(ledPin, OUTPUT);
    pinMode(dhtPin, INPUT_PULLUP);
    analogValue = analogRead(A0);
    Wire.begin(0x08);
    Wire.onReceive(receiveCommand);
    Wire.onRequest(sendInputs);
}

void loop() {
    const uint16_t a0 = sampleChannel(A0) / 16;
    const uint16_t ambient = sampleChannel(A2);
    const uint16_t object = sampleChannel(A3);
    noInterrupts();
    analogValue = a0;
    ambientSum = ambient;
    objectSum = object;
    interrupts();
    static unsigned long lastRead = 0;
    if (millis() - lastRead >= 2500) {
        lastRead = millis();
        Serial.print(F("A2sum="));
        Serial.print(ambient);
        Serial.print(F(" A3sum="));
        Serial.println(object);
        uint8_t raw[5] = {};
        const bool valid = readDht11(raw);
        noInterrupts();
        climate[0] = valid ? 0xD3 : 0;
        for (uint8_t i = 0; i < sizeof(raw); ++i) {
            climate[i + 1] = raw[i];
        }
        interrupts();
    }
    delay(10);
}
