#ifndef __EM_STREAM_H_
#define __EM_STREAM_H_

#ifdef ARDUINO
    #include <Arduino.h>
    #include <HardwareSerial.h>
#elif ESP_PLATFORM
    #include "driver/uart.h"
    #include "freertos/FreeRTOS.h"
    #include "freertos/task.h"
#endif

#include <string>
#include <cstdint>
#include <cstring>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
    unsigned long millis();
}
#else
    unsigned long millis();
#endif    
void tDelay(uint32_t pauseMs, bool yieldIfNoTicks);

// The abstract stream class used by devices that need a read stream interface
class EmStreamRx {
public:
    virtual int available() = 0;
    virtual int peek() = 0;
    virtual int read() = 0;
    virtual size_t read(uint8_t*, size_t) = 0;
    virtual size_t readBytes(char* buffer, size_t length) {
        return read((uint8_t*)buffer, length);
    }
    virtual size_t readBytes(uint8_t* buffer, size_t length) {
        return read(buffer, length);
    }
    virtual size_t readBytes(char* buffer, size_t length, size_t timeoutMillis) {
        return readBytes((uint8_t*)buffer, length, timeoutMillis);
    }
    virtual size_t readBytes(uint8_t* buffer, size_t length, size_t timeoutMillis) {
        size_t startMillis = millis();
        size_t bytesRead = 0;
        while (bytesRead < length && (millis() - startMillis) < timeoutMillis) {
            int bytesAvailable = available();
            if (bytesAvailable > 0) {
                size_t bytesRemaining = length - bytesRead;
                bytesRead += readBytes(&buffer[bytesRead],
                                       static_cast<size_t>(bytesAvailable) > bytesRemaining ? bytesRemaining : static_cast<size_t>(bytesAvailable));
            } else {
#ifdef ESP_PLATFORM
                // Nothing to read: sleep 1 tick (i.e. do not starve lower priority tasks)
                vTaskDelay(1);
#endif
            }
        }
        return bytesRead;
    }
};

// The abstract stream class used by devices that need a write stream interface
class EmStreamTx {
public:
	virtual size_t write(uint8_t byte) = 0;
	virtual size_t write(const void* buffer, int buffLen) = 0;
	virtual size_t write(const char* text) {
        return write(text, strlen(text));
    }
};

// The abstract stream class used by devices that need both read and write stream interfaces
class EmStream: public EmStreamRx, public EmStreamTx {
};

// The printing facilitator for serial streams. 
// It provides printf and println methods for convenience.
class EmPrint: public EmStreamTx {
public:   
    size_t print(const char* s) {
        if (s == nullptr) {
            return 0;
        }
        // Write the whole string at once (i.e. not one driver call per char)
        return write(s, static_cast<int>(strlen(s)));
    }
    size_t print(int n) { return printf("%d", n); }
    
    size_t println() { return print("\n"); }
    size_t println(const char* s) { size_t n = print(s); print("\n"); return n+1; }
    size_t println(int n) { size_t len = print(n); print("\n"); return len+1; }
    size_t printf(const char *format, ...);
};

// The abstract serial stream class used by devices that need a serial communication
class EmSerialStream: public EmStreamRx, public EmPrint 
{
public:
#ifdef EM_HW_SERIAL_AVR
	virtual void begin(unsigned long baud, uint32_t config=SERIAL_8N1) = 0;
#elif ARDUINO
	virtual void begin(unsigned long baud, 
                       uint32_t config=SERIAL_8N1, 
                       int8_t rxPin=-1, 
                       int8_t txPin=-1) = 0;
#elif ESP_PLATFORM
	virtual bool begin(unsigned long baud, int8_t rxPin=-1, int8_t txPin=-1) = 0;
	virtual bool begin(const uart_config_t& uart_config, int8_t rxPin=-1, int8_t txPin=-1) = 0;
#endif        
	virtual void end() = 0;
    virtual bool isInitialized() const = 0;
	virtual void flush(bool txOnly=true) = 0;
    virtual void flushRxBuffer() = 0;
    virtual int getBaudRate() = 0;
    virtual bool setBaudRate(int baudRate) = 0;
};

// Helper to change baud rate within a specific session
struct EmSerialBaudSession {
    EmSerialBaudSession(EmSerialStream& serial, int sessionBaudRate)
        : m_serial(serial), m_curBaud(serial.getBaudRate()), m_newBaud(sessionBaudRate) {
        if (m_curBaud != m_newBaud) {
            m_serial.setBaudRate(m_newBaud);
        }
        }
    ~EmSerialBaudSession() {
        if (m_curBaud != m_newBaud) {
            m_serial.setBaudRate(m_curBaud);
        }
    }
    EmSerialStream& m_serial;
    int m_curBaud, m_newBaud;
};

#endif //__EM_STREAM_H_