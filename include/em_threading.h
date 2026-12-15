#ifndef __EM_THREADING__H_
#define __EM_THREADING__H_

#include "em_defs.h"

// 'EmMutex' and 'EmLockGuard' definitions are used to abstract thread locking mechanisms
// so you can define them in your code in a platform-independent way (i.e. platforms that do not have <mutex>).

#ifdef EM_MULTITHREAD

// Thread safe atomic basic types
#include <atomic>
using ts_bool = std::atomic<bool>;
using ts_int8 = std::atomic<int8_t>;
using ts_uint8 = std::atomic<uint8_t>;
using ts_int16 = std::atomic<int16_t>;
using ts_uint16 = std::atomic<uint16_t>;
using ts_int32 = std::atomic<int32_t>;
using ts_uint32 = std::atomic<uint32_t>;
//using ts_int64 = std::atomic<int64_t>;   -> NOT USABLE IN 32bit architecture 
//using ts_uint64 = std::atomic<uint64_t>; -> NOT USABLE IN 32bit architecture 

#include <mutex>
using EmMutex = std::mutex;
using EmMutexLock = std::lock_guard<std::mutex>;
// Movable lock (e.g. to be held by an object for its whole lifetime)
using EmMutexUniqueLock = std::unique_lock<std::mutex>;
// NOTE: a std::mutex can NOT be locked from an ISR, use 'EmSpinLockISR' instead.
using EmMutexLockISR [[deprecated("std::mutex is not ISR safe, use EmSpinLockISR")]] = std::lock_guard<std::mutex>;
class EmMutexDualLock {
public:
    EmMutexDualLock(EmMutex& m1, EmMutex& m2)
     : lock1(m1, std::defer_lock), 
       lock2(m2, std::defer_lock) {
        std::lock(lock1, lock2);
    }

private:
    std::unique_lock<EmMutex> lock1;
    std::unique_lock<EmMutex> lock2;
};

#ifdef EM_ESP
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// EmSpin class can ONLY be used in small and quick pieces of code like arithmetical operations
class EmSpin: public portMUX_TYPE {
public: 
    EmSpin() : portMUX_TYPE(portMUX_INITIALIZER_UNLOCKED) {} 
};

class EmSpinLock {
public: 
    EmSpinLock(EmSpin& spin)
     : m_spin(spin) {
        taskENTER_CRITICAL(&m_spin);
    }
    ~EmSpinLock() {
        taskEXIT_CRITICAL(&m_spin);
    }
private:
    EmSpin& m_spin;
};

class EmSpinLockISR {
public: 
    EmSpinLockISR(EmSpin& spin)
     : m_spin(spin) {
        taskENTER_CRITICAL_ISR(&m_spin);
    }
    ~EmSpinLockISR() {
        taskEXIT_CRITICAL_ISR(&m_spin);
    }
private:
    EmSpin& m_spin;
};
#endif // ESP

#else

class EmMutex {};

class EmMutexLock {
public:
    EmMutexLock(EmMutex&) {}
};

class EmMutexUniqueLock {
public:
    EmMutexUniqueLock(EmMutex&) {}
};

class EmMutexDualLock {
public:
    EmMutexDualLock(EmMutex&, EmMutex&) {}
};

// Thread safe atomic basic types
using ts_bool = bool;
using ts_int8 = int8_t;
using ts_uint8 = uint8_t;
using ts_int16 = int16_t;
using ts_uint16 = uint16_t;
using ts_int32 = int32_t;
using ts_uint32 = uint32_t;
//using ts_int64 = int64_t;   -> NOT USABLE IN 32bit architecture 
//using ts_uint64 = uint64_t; -> NOT USABLE IN 32bit architecture 

#endif
#endif