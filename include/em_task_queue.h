#ifndef __EM_TASK_QUEUE_H
#define __EM_TASK_QUEUE_H

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <type_traits>

// Converts milliseconds into FreeRTOS ticks for queue/semaphore waits.
// - 'portMAX_DELAY' means "wait forever" and is passed through unchanged
//   (pdMS_TO_TICKS(portMAX_DELAY) would overflow into a ~49 days wait).
// - Rounds UP so a short non zero wait (e.g. 5ms at 100Hz) waits at least 1 tick
//   instead of not waiting at all.
inline TickType_t emMsToWaitTicks(uint32_t ms) {
    if (ms == portMAX_DELAY) {
        return portMAX_DELAY;
    }
    uint64_t ticks = (static_cast<uint64_t>(ms) * configTICK_RATE_HZ + 999) / 1000;
    return (ticks >= portMAX_DELAY) ? portMAX_DELAY - 1 : static_cast<TickType_t>(ticks);
}

template <typename T>
class EmTaskQueue {
    // Ensure the type is safe to copy via raw bytes (FreeRTOS requirement)
    static_assert(std::is_trivially_copyable<T>::value, "EmTaskQueue item type must be trivially copyable");

public:
    // Create a queue with a maximum number of items
    explicit EmTaskQueue(UBaseType_t queueLength) {
        m_handle = xQueueCreate(queueLength, sizeof(T));
    }

    ~EmTaskQueue() {
        if (m_handle != nullptr) {
            vQueueDelete(m_handle);
        }
    }

    // Prevent copying to avoid double deletion of the handle
    EmTaskQueue(const EmTaskQueue&) = delete;
    EmTaskQueue& operator=(const EmTaskQueue&) = delete;

    // Allow moving
    EmTaskQueue(EmTaskQueue&& other) noexcept : m_handle(other.m_handle) {
        other.m_handle = nullptr;
    }

    EmTaskQueue& operator=(EmTaskQueue&& other) noexcept {
        if (this != &other) {
            if (m_handle != nullptr) {
                vQueueDelete(m_handle);
            }
            m_handle = other.m_handle;
            other.m_handle = nullptr;
        }
        return *this;
    }

    // Push an item to the back of the queue
    bool push(const T& item, uint32_t waitIfFullMillis = 0) {
        if (m_handle == nullptr) {
            return false;
        }
        return xQueueSend(m_handle, &item, emMsToWaitTicks(waitIfFullMillis)) == pdTRUE;
    }

    // Push an item from an Interrupt Service Routine (ISR)
    bool pushFromISR(const T& item, BaseType_t* higher_priority_task_woken) {
        if (m_handle == nullptr) {
            return false;
        }
        return xQueueSendFromISR(m_handle, &item, higher_priority_task_woken) == pdTRUE;
    }

    // Pull an item from the queue
    bool pull(T& item, uint32_t waitIfEmptyMillis = 0) {
        if (m_handle == nullptr) {
            return false;
        }
        return xQueueReceive(m_handle, &item, emMsToWaitTicks(waitIfEmptyMillis)) == pdTRUE;
    }

    // Copies the first item without removing it from the queue
    bool peek(T& item, uint32_t waitIfEmptyMillis = 0) const {
        if (m_handle == nullptr) {
            return false;
        }
        return xQueuePeek(m_handle, &item, emMsToWaitTicks(waitIfEmptyMillis)) == pdTRUE;
    }

    // Pull an item from an Interrupt Service Routine (ISR)
    bool pullFromISR(T& item, BaseType_t* higher_priority_task_woken) {
        if (m_handle == nullptr) {
            return false;
        }
        return xQueueReceiveFromISR(m_handle, &item, higher_priority_task_woken) == pdTRUE;
    }

    // Get the number of messages waiting in the queue
    UBaseType_t messagesWaiting() const {
        if (m_handle == nullptr) {
            return 0;
        }
        return uxQueueMessagesWaiting(m_handle);
    }

    // Check if the queue handle is valid
    bool isValid() const { return m_handle != nullptr; }
    bool isNotValid() const { return !isValid(); }

    // --- Status Verification Methods ---

    // Returns true if the queue is empty (for use in Tasks)
    bool isEmpty() const {
        if (m_handle == nullptr) {
            return true;
        }
        return uxQueueMessagesWaiting(m_handle) == 0;
    }

    // Returns true if the queue is NOT empty (for use in Tasks)
    bool isNotEmpty() const {
        return !isEmpty();
    }
    
    // Returns true if the queue is full (for use in Tasks)
    bool isFull() const {
        if (m_handle == nullptr) {
            return true;
        }
        // Returns the number of free slots remaining in the queue
        return uxQueueSpacesAvailable(m_handle) == 0;
    }

    // Returns true if the queue is NOT full (for use in Tasks)
    bool isNotFull() const {
        return !isFull();
    }

    // Returns true if the queue is empty (safe for use in ISRs)
    bool isEmptyFromISR() const {
        if (m_handle == nullptr) {
            return true;
        }
        return xQueueIsQueueEmptyFromISR(m_handle) == pdTRUE;
    }

    // Returns true if the queue is NOT empty (safe for use in ISRs)
    bool isNotEmptyFromISR() const {
        return !isEmptyFromISR();
    }

    // Returns true if the queue is full (safe for use in ISRs)
    bool isFullFromISR() const {
        if (m_handle == nullptr) {
            return true;
        }
        return xQueueIsQueueFullFromISR(m_handle) == pdTRUE;
    }

    // Returns true if the queue is NOT full (safe for use in ISRs)
    bool isNotFullFromISR() const {
        return !isFullFromISR();
    }

private:
    QueueHandle_t m_handle = nullptr;
};

#endif