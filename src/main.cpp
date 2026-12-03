#include <Arduino.h>

constexpr uint8_t pump1Pin = 15;
constexpr uint32_t cycleDurationMs = 5000;
constexpr uint32_t halfCycleMs = cycleDurationMs / 2;
constexpr uint32_t statusIntervalMs = 250;
constexpr uint32_t updateIntervalMs = 20;
uint32_t lastStatusMs = 0;
uint32_t lastUpdateMs = 0;

void setup()
{
  Serial.begin(115200);
  pinMode(pump1Pin, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(LEDG, OUTPUT);
  pinMode(LEDB, OUTPUT);
  analogWriteResolution(8);
}

void loop()
{
  const uint32_t nowMs = millis();
  if (static_cast<uint32_t>(nowMs - lastUpdateMs) < updateIntervalMs)
  {
    return;
  }
  lastUpdateMs = nowMs;

  const uint32_t phaseMs = nowMs % cycleDurationMs;
  const uint32_t rampMs = phaseMs <= halfCycleMs
                              ? phaseMs
                              : cycleDurationMs - phaseMs;
  const uint8_t duty = static_cast<uint8_t>((rampMs * 255UL) / halfCycleMs);
  const bool rampingUp = phaseMs < halfCycleMs;

  analogWrite(pump1Pin, duty);
  analogWrite(LED_BUILTIN, duty);

  // LEDR shares the Nano 33 BLE's USB D- pin, so only use green and blue.
  const uint8_t green = rampingUp ? duty : 0;
  const uint8_t blue = rampingUp ? 0 : duty;
  analogWrite(LEDG, 255 - green);
  analogWrite(LEDB, 255 - blue);

  if (Serial && static_cast<uint32_t>(nowMs - lastStatusMs) >= statusIntervalMs)
  {
    lastStatusMs = nowMs;
    Serial.print("Pump 1 ramping ");
    Serial.print(rampingUp ? "up" : "down");
    Serial.print(" | level: ");
    Serial.print((static_cast<uint16_t>(duty) * 100U) / 255U);
    Serial.println("%");
  }
}
