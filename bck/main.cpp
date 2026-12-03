#include <Arduino.h>

constexpr uint8_t pump1Pin = 15;
constexpr uint32_t cycleDurationMs = 5000;
constexpr uint32_t halfCycleMs = cycleDurationMs / 2;

void setup()
{
  pinMode(pump1Pin, OUTPUT);
  analogWriteResolution(8);
}

void loop()
{
  const uint32_t phaseMs = millis() % cycleDurationMs;
  const uint32_t rampMs = phaseMs <= halfCycleMs
                              ? phaseMs
                              : cycleDurationMs - phaseMs;
  const uint8_t duty = static_cast<uint8_t>((rampMs * 255UL) / halfCycleMs);

  analogWrite(pump1Pin, duty);
}
