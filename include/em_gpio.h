#ifndef __EM_GPIO_H_
#define __EM_GPIO_H_

#include "em_defs.h"

#ifdef ARDUINO
#include <Arduino.h>
#elif ESP_PLATFORM
#include <stdint.h>

// Define Arduino-style constants
#define INPUT        0
#define OUTPUT       1
#define INPUT_PULLUP 2
#define LOW          0
#define HIGH         1

void pinMode(int pin, int mode);
void digitalWrite(int pin, int level);
int digitalRead(int pin);
// Reads the raw ADC1 value of the pin (0 if the pin is not an ADC1 pin or the read failed).
// It is thread safe.
int analogRead(int pin);

#endif

// Reads the analog pin 'iterations' times waiting 'iterationDelayMs' between reads.
// With 3 or more iterations the min and max reads are discarded (i.e. spikes filter)
// and the average of the other reads is returned, otherwise it returns the plain average.
// NOTE: defined in the header since it is a template (i.e. it must be visible to callers).
template<class T=float>
T readAnalog(uint8_t pin, uint16_t iterations, uint16_t iterationDelayMs) {
    if (iterations == 0) {
        return static_cast<T>(0);
    }
    uint16_t minVal = 65535, maxVal = 0;
    uint32_t sum = 0;
    for (uint16_t i = 0; i < iterations; i++) {
        if (i > 0 && iterationDelayMs > 0) {
            tDelay(iterationDelayMs, true);
        }
        const uint16_t adc = static_cast<uint16_t>(analogRead(pin));
        sum += adc;
        if (adc < minVal) minVal = adc;
        if (adc > maxVal) maxVal = adc;
    }
    if (iterations < 3) {
        return static_cast<T>(sum) / static_cast<T>(iterations);
    }
    return static_cast<T>(sum - maxVal - minVal) / static_cast<T>(iterations - 2);
}

#endif //__EM_GPIO_H_
