#ifndef __EM_DEFS__H_
#define __EM_DEFS__H_
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <math.h>

#ifdef ARDUINO
    // This code compiles ONLY if you are using the Arduino framework
    #include <Arduino.h>
#elif ESP_PLATFORM
    // This code compiles if you are using ESP-IDF
#endif

#if defined(ESP_PLATFORM) || defined(ESP32) || defined(ESP8266)
    #include <freertos/FreeRTOS.h>
    #include <freertos/task.h>    
    #define EM_ESP
    #define EM_STD_LIB  // Use of standard library (AVR arduinos does not have it!)
    #define EM_WIFI
    #define EM_BLE
    #define EM_MULTITHREAD
    #define EM_NVS
    #define EM_TIME
#if defined(ESP_PLATFORM) || defined(ESP32)
    #include "soc/soc_caps.h"
#endif
// Multi core chips (e.g. ESP32, ESP32-S3, ESP32-P4) unless FreeRTOS is set to run on a single core
#if defined(SOC_CPU_CORES_NUM) && (SOC_CPU_CORES_NUM > 1) && !defined(CONFIG_FREERTOS_UNICORE)
    #define EM_MULTICORE
    #define EM_CORES_COUNT 2
#else
    #define EM_CORES_COUNT 1
#endif

    enum class EmCoreId: uint8_t {
        core0 = 0, 
        // In general, system tasks are pinned to core 0 and user tasks to core 1
        coreSystemTask = 0,
    #ifdef EM_MULTICORE
        core1 = 1,
        coreUserTask = 1,
    #else
        coreUserTask = 0, // User & system tasks run on single core 
    #endif
    };

    // Pauses the task for at least 'pauseMs' milliseconds.
    // The pause is rounded UP to the tick period (e.g. with a 100Hz tick, 1..10ms -> 1 tick = 10ms),
    // so the task never waits less than requested (e.g. sensor timings).
    // Since the task really sleeps, lower priority tasks (e.g. IDLE) can run and the task
    // watchdog is fed.
    //
    // 'yieldIfNoTicks' is used only for 'pauseMs' = 0: if true the task yields to other
    // ready tasks of same or higher priority (NOTE: a yield does NOT let IDLE run!).
    inline void tDelay(uint32_t pauseMs, bool yieldIfNoTicks) {
        // NOTE: 'pdMS_TO_TICKS' rounds down (e.g. 5ms -> 0 ticks at 100Hz)!
        const TickType_t ticks = static_cast<TickType_t>(
            (static_cast<uint64_t>(pauseMs) * configTICK_RATE_HZ + 999) / 1000);
        if (ticks > 0) {
            vTaskDelay(ticks);
        } else 
        if (yieldIfNoTicks) {
            taskYIELD();
        }
    }

#else
    #define EM_CORES_COUNT 1
    enum class EmCoreId: uint8_t {
        core0 = 0, 
        coresystemTask = 0,
        coreUserTask = 0,
    };

    inline void tDelay(uint32_t ms, bool delayAtLeastOneTick) {
        //delay(ms);        
    }
#endif

#ifndef F
    #define F(x) (x)  
#endif

#if defined(AVR)
    #define EM_EEPROM
    #define EM_HW_SERIAL_AVR
#endif


#ifdef ARDUINO
    #if defined(ARDUINO_NANO_ESP32)
        #define USB_SERIAL_CLASS USBCDC
    #elif defined(ARDUINO_ESP32C3_DEV) || defined(ARDUINO_ESP32S3_DEV)
        #define USB_SERIAL_CLASS HWCDC
    #else
        #define USB_SERIAL_CLASS HardwareSerial
    #endif  

    #ifdef EM_ESP
        inline void restart() {
            ESP.restart();
        }
    #endif
  
#elif ESP_PLATFORM
    #include "esp_system.h"
    #include <esp_timer.h>
    #include "em_usb_serial.h"

    extern "C" {
    inline unsigned long millis() {
        return (unsigned long)(esp_timer_get_time() / 1000);
    }
    }
    inline void restart() {
        esp_restart();
    }

    class EmUsbSerial;
    #define USB_SERIAL_CLASS EmUsbSerial
    // The Arduino like Serial global object
    extern USB_SERIAL_CLASS Serial;
#endif    


#if __cplusplus >= 201402L
    #define DEPRECATED          [[deprecated]]
    #define DEPRECATED_MSG(msg) [[deprecated(msg)]]
#else
    #define DEPRECATED
    #define DEPRECATED_MSG(msg)
#endif

#define SIZE_OF(x) (sizeof((x))/sizeof((x[0])))

#ifndef MIN
#define MIN(x, y) ((x)<(y) ? (x) : (y))
#endif
#ifndef MAX
#define MAX(x, y) ((x)>(y) ? (x) : (y))
#endif

inline bool isNullOrEmpty(const char* str) {
    return str==nullptr || str[0]==0;
}

// Returns the power of 10`^ exp as an integer number
// This method will avoid using the "double pow10(...)" implementation
// Returns 10^exp as integer (exp > 9 overflows int32_t: INT32_MAX is returned)
inline int32_t iPow10(size_t exp) {
    // NOTE: no 'pow' (i.e. floating point result might be 99.999.. -> 99)
    int32_t res = 1;
    for (size_t i = 0; i < exp; ++i) {
        if (res > INT32_MAX / 10) {
            return INT32_MAX;
        }
        res *= 10;
    }
    return res;
}

// Returns the integer rounded number
template <class real_type>
inline int32_t iRound(real_type num) {
    return num >= 0 ? static_cast<int32_t>(num+.5) : 
                      static_cast<int32_t>(num-0.5);
}

// Returns the float or double rounded number with the required decimal digits precision
template <class real_type>
inline real_type fRound(real_type num, uint8_t decimal_digits) {
    // NOTE: factor has the same precision of the number (i.e. a 'float' factor loses double precision)
    const real_type digitsFactor = static_cast<real_type>(pow(10, decimal_digits));
    return static_cast<real_type>(round(num*digitsFactor)/digitsFactor);
}


// Returns the integer multiplied number: num1 * num2
template <class real_type>
inline int32_t iMolt(real_type num1, real_type num2) {
    return static_cast<int32_t>(num1 * num2);
}

// Returns the integer division number: num1 / num2
template <class real_type>
inline int32_t iDiv(real_type num1, real_type num2) {
    return static_cast<int32_t>(num1 / num2);
}

// The abstract 'updatable' object class
class EmUpdatable {
public:
    virtual void update() = 0;
};

// Simple updater object
template <EmUpdatable* updatableObjects[], uint8_t size>
class EmUpdater {
public:
    void update() {
        for (uint8_t i=0; i < size; i++) {
            updatableObjects[i]->update();
        }
    }
};

// to_ptr function can be used in template classes that need both reference
// and pointer types implementation
template<typename T>
inline T* to_ptr(T& obj) { return &obj; }

template<typename T>
inline T* to_ptr(T* obj) { return obj; }

// to_str converts numbers to strings
inline const char* to_str(char* buf, size_t bufLen, uint8_t n) {
    snprintf(buf, bufLen, "%u", n);
    return buf;
}
inline const char* to_str(char* buf, size_t bufLen, uint16_t n) {
    snprintf(buf, bufLen, "%u", n);
    return buf;
}
inline const char* to_str(char* buf, size_t bufLen, uint32_t n) {
    snprintf(buf, bufLen, "%lu", n);
    return buf;
}

inline const char* to_str(char* buf, size_t bufLen, int8_t n) {
    snprintf(buf, bufLen, "%d", n);
    return buf;
}
inline const char* to_str(char* buf, size_t bufLen, int16_t n) {
    snprintf(buf, bufLen, "%d", n);
    return buf;
}
inline const char* to_str(char* buf, size_t bufLen, int32_t n) {
    snprintf(buf, bufLen, "%ld", n);
    return buf;
}

inline const char* to_str(char* buf, size_t bufLen, float n) {
    snprintf(buf, bufLen, "%g", n);
    return buf;
}

inline const char* to_str(char* buf, size_t bufLen, double n) {
    snprintf(buf, bufLen, "%g", n);
    return buf;
}


#endif