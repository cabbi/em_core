#ifndef __EM_TASK_STATIC_QUEUE_H
#define __EM_TASK_STATIC_QUEUE_H

#include <type_traits>
#include <cstdint>
#include <cstddef>

#include "em_defs.h"
#include "em_threading.h"
#include "em_timeout.h"
#include "em_task_queue.h"
#include "freertos/semphr.h"

// The queue operation result
enum class EmQueueResult : uint8_t {
    OK = 0,
    ERROR_INVALID_QUEUE,
    ERROR_FULL,
    ERROR_EMPTY
};

inline const char* EmQueueResultToText(EmQueueResult result) {
    switch (result) {
        case EmQueueResult::OK:                       return "OK";
        case EmQueueResult::ERROR_INVALID_QUEUE:      return "Invalid queue";
        case EmQueueResult::ERROR_FULL:               return "Queue full";
        case EmQueueResult::ERROR_EMPTY:              return "Queue empty";
        default :                                     return "Unknown result";
    }
}

// TODO: make a base class for EmTaskStaticQueue that gets the static array as a parameter.
//       This way T might be whatever and should not have the default constructor.

// A static queue that uses a fixed-size array to store items and and
// EmTaskQueue to manage the indices of the items in the array.
//
// Thread safety:
//  - Any number of tasks can push and pull concurrently.
//  - Slots are written in a circular order (i.e. 'm_headIndex'), so a slot can be reused
//    only once ALL the previous pulls completed their callback. Pushes are serialized by
//    'm_pushMutex' and pulls (including 'freeOldest') by 'm_pullMutex': a slot being copied
//    by a pull callback can never be overwritten by a push.
//  - Callbacks are called while holding the push/pull lock: keep them short and do NOT
//    push/pull the same queue from within a callback (dead lock).
//
// NOTE:
//  - We intentionally avoid using 'std::function' for callbacks here because:
//    1. HEAP ALLOCATION RISK: If a lambda captures variables, 'std::function' can
//       silently trigger a hidden malloc() to store the context. On an MCU handling
//       high-frequency queue events, this causes severe heap fragmentation and crashes.
//    2. PERFORMANCE OVERHEAD: It introduces virtual table call indirection and runtime
//       type-checking, which slows down execution compared to direct function pointers.
//    Instead, we use raw function pointers paired with a 'void* context' argument.
//    This guarantees 100% compile-time, zero-allocation memory safety on the MCU.
template<typename T, size_t QueueSize>
class EmTaskStaticQueue {
public:
    // Callback types for push and pull operations
    typedef void (*PushCallback)(T& internalSlot, void* context);
    typedef void (*PullCallback)(T& internalSlot, void* context);

    EmTaskStaticQueue(T items[])
     : m_queue(QueueSize),
       m_headIndex(0),
       m_freeSlots(xSemaphoreCreateCounting(QueueSize, QueueSize)),
       m_items(items) {}
    virtual ~EmTaskStaticQueue() {
        if (m_freeSlots != nullptr) vSemaphoreDelete(m_freeSlots);
    }

    EmTaskStaticQueue(const EmTaskStaticQueue&) = delete;
    EmTaskStaticQueue& operator=(const EmTaskStaticQueue&) = delete;

    // Push an item into the queue if there is space, invoking the callback to fill the item.
    // If the queue is full, it can optionally free the oldest item to make space.
    // 'waitIfFullMillis' is the max time to wait for a free slot ('portMAX_DELAY' = forever).
    virtual EmQueueResult push(PushCallback cb,
                               void* context,
                               bool freeOldestItemIfFull,
                               uint32_t waitIfFullMillis = 0) {
        if (!isValid() || cb == nullptr) {
            return EmQueueResult::ERROR_INVALID_QUEUE;
        }

        EmMutexLock pushLock(m_pushMutex);
        // Reserve a free slot
        if (xSemaphoreTake(m_freeSlots, 0) != pdTRUE) {
            TickType_t ticksToWait = emMsToWaitTicks(waitIfFullMillis);
            if (freeOldestItemIfFull) {
                // NOTE: 'freeOldest' might find the queue empty if consumers pulled the
                //       remaining items and are still copying them (i.e. slots not yet
                //       released): in that case wait at least 1 tick for them to finish.
                freeOldest();
                if (ticksToWait == 0) {
                    ticksToWait = 1;
                }
            }
            if (xSemaphoreTake(m_freeSlots, ticksToWait) != pdTRUE) {
                return EmQueueResult::ERROR_FULL;
            }
        }

        // The slot at 'm_headIndex' is free: slots are released in FIFO order
        // (pulls are serialized) and written in the same circular order.
        cb(m_items[m_headIndex], context);
        if (!m_queue.push(m_headIndex, 0)) {
            // Should never happen (index queue has the same size as the slots)
            xSemaphoreGive(m_freeSlots);
            return EmQueueResult::ERROR_FULL;
        }
        m_headIndex = (m_headIndex + 1) % QueueSize;
        return EmQueueResult::OK;
    }

    // Pull an item from the queue if any and invoke the callback with the item.
    // 'waitIfEmptyMillis' is the max time to wait for an item ('portMAX_DELAY' = forever).
    virtual EmQueueResult pull(PullCallback cb,
                               void* context,
                               uint32_t waitIfEmptyMillis = 0) {
        if (!isValid()) {
            return EmQueueResult::ERROR_INVALID_QUEUE;
        }

        // Wait for an item WITHOUT holding the pull lock (i.e. do not block 'freeOldest')
        size_t index;
        if (waitIfEmptyMillis > 0 && !m_queue.peek(index, waitIfEmptyMillis)) {
            return EmQueueResult::ERROR_EMPTY;
        }

        EmMutexLock pullLock(m_pullMutex);
        if (!m_queue.pull(index, 0)) {
            return EmQueueResult::ERROR_EMPTY;
        }
        if (cb != nullptr) {
            cb(m_items[index], context);
        }
        // Release the slot only once the callback is done with it
        xSemaphoreGive(m_freeSlots);
        return EmQueueResult::OK;
    }

    // Free the oldest item in the queue, if any.
    virtual EmQueueResult freeOldest() {
        return pull(nullptr, nullptr, 0);
    }

    virtual bool isValid() const { return m_queue.isValid() && m_freeSlots != nullptr; }
    virtual bool isNotValid() const { return !isValid(); }
    virtual bool isEmpty() const { return m_queue.isEmpty(); }
    virtual bool isNotEmpty() const { return m_queue.isNotEmpty(); }
    virtual bool isFull() const { return m_queue.isFull(); }
    virtual bool isNotFull() const { return m_queue.isNotFull(); }

protected:
    // Member vars
    EmTaskQueue<size_t> m_queue;
    size_t m_headIndex;
    SemaphoreHandle_t m_freeSlots;
    EmMutex m_pushMutex;
    EmMutex m_pullMutex;
    T* m_items;
};

// A static queue that uses a fixed-size array to store items.
// This class is a convenience wrapper around EmTaskStaticQueue that allows pushing and pulling items directly by value.
// T must have default constructor and be a trivial copyable type to ensure safe copying of items in the queue.
template<typename T, size_t QueueSize>
class EmTaskStaticQueueValue : public EmTaskStaticQueue<T, QueueSize> {
public:
    static_assert(std::is_trivially_copyable<T>::value,
        "ERROR: Type T must be trivially copyable to use EmTaskStaticQueueValue! Use the callback Base class instead.");

    EmTaskStaticQueueValue() : EmTaskStaticQueue<T, QueueSize>(m_values) {}

    using typename EmTaskStaticQueue<T, QueueSize>::PushCallback;
    using typename EmTaskStaticQueue<T, QueueSize>::PullCallback;
    using EmTaskStaticQueue<T, QueueSize>::push;
    using EmTaskStaticQueue<T, QueueSize>::pull;

    virtual EmQueueResult push(const T& item,
                               bool freeOldestItemIfFull,
                               uint32_t waitIfFullMillis = 0) {
        return push([](T& slot, void* ctx) {
            slot = *static_cast<const T*>(ctx);
        }, const_cast<T*>(&item), freeOldestItemIfFull, waitIfFullMillis);
    }

    virtual EmQueueResult pull(T& item,
                               uint32_t waitIfEmptyMillis = 0) {
        // NOTE: the lambda must match 'PullCallback' exactly (i.e. 'T&', not 'const T&')
        //       to be convertible into a function pointer.
        return pull([](T& slot, void* ctx) {
            *static_cast<T*>(ctx) = slot;
        }, &item, waitIfEmptyMillis);
    }

protected:
    T m_values[QueueSize];
};

#endif // __EM_TASK_STATIC_QUEUE_H
