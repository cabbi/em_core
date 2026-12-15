#ifndef __EM_VALUE_SYNC__H_
#define __EM_VALUE_SYNC__H_

#include "em_defs.h"
#include "em_value.h"
#include "em_iterator.h"


// The flags assigned to each synchronized item
enum class EmSyncFlags: uint8_t {
    none = 0x00,     // No syncing
    canRead  = 0x01, // The item can be read but read can fail and synching moves forward
    mustRead = 0x02, // The item must be read if not, then item synching stops
    canWrite = 0x04, // Item can be written
    // Combination flags
    canReadCanWrite = 0x05,
    mustReadCanWrite = 0x06,
    // Internal flags
    _firstRead = 0x10,    // The item has never been read
    _pendingWrite = 0x20,  // The item has a pending write (i.e. setValue failed)
    // TODO: _valueChanged = 0x40   // The item value has changed
};

inline EmSyncFlags operator~ (EmSyncFlags a) { return static_cast<EmSyncFlags>(static_cast<uint8_t>(~static_cast<uint8_t>(a))); }
inline EmSyncFlags operator|(EmSyncFlags a, EmSyncFlags b) { return static_cast<EmSyncFlags>(static_cast<uint8_t>(a) | static_cast<uint8_t>(b)); }
inline EmSyncFlags operator&(EmSyncFlags a, EmSyncFlags b) { return static_cast<EmSyncFlags>(static_cast<uint8_t>(a) & static_cast<uint8_t>(b)); }
// NOTE: do NOT cast 'a' to 'int&': 'EmSyncFlags' is 1 byte, an 'int&' access touches 4 bytes!
inline EmSyncFlags& operator|=(EmSyncFlags& a, EmSyncFlags b) { a = a | b; return a; }
inline EmSyncFlags& operator&=(EmSyncFlags& a, EmSyncFlags b) { a = a & b; return a; }

enum class CheckNewValueResult: int8_t {
    noChange = 0,
    valueChanged,
    mustReadFailed,
    pendingWrite
};

// Forward declaration
template <class EmSyncItemOfT, class T>
class EmSyncValues;

// The synchronized value class.
template <class EmValueOfT, class T>
class EmSyncValue: public EmValueOfT {
    template <class A, class B> friend class EmSyncValues;
public:
    // NOTE: default flag is 'canReadCanWrite' to allow this class to be used as virtual base class!
    EmSyncValue(EmSyncFlags flags = EmSyncFlags::canReadCanWrite) 
     : m_flags(flags|EmSyncFlags::_firstRead) {}

    virtual ~EmSyncValue() = default;

    virtual CheckNewValueResult checkNewValue(T& currentValue) {
        // Pending write? 
        if (isPendingWrite()) { 
            return CheckNewValueResult::pendingWrite; 
        }
        // Can we read the item value?
        if (writeOnly()) {
            return CheckNewValueResult::noChange;
        }
        // Get the value and check the operation result
        EmGetValueResult res = this->getValue(currentValue);
        if (EmGetValueResult::failed == res) {
            // Get the value failed
            if (mustRead()) {
                // Read cannot fail!
                return CheckNewValueResult::mustReadFailed;
            }
            // Read can fail (e.g. device is turned off or offline)
            return CheckNewValueResult::noChange;
        }
        // Get value succeeded
        if (this->isFirstRead()) {
            setFirstRead(false);
            return CheckNewValueResult::valueChanged;
        }
        return EmGetValueResult::succeedNotEqualValue == res ?
               CheckNewValueResult::valueChanged :
               CheckNewValueResult::noChange;
    }

    virtual void doPendingWrite(T& currentValue) {
        if (this->setValue(currentValue)) {
            setFirstRead(false);
            setPendingWrite(false);
        }
    }

    virtual bool canRead() const {
        return 0 != static_cast<int>(m_flags & EmSyncFlags::canRead);
    }

    virtual bool mustRead() const {
        return 0 != static_cast<int>(m_flags & EmSyncFlags::mustRead);
    }

    virtual bool readOnly() const {
        return 0 == static_cast<int>(m_flags & EmSyncFlags::canWrite);
    }

    virtual bool writeOnly() const {
        return 0 == static_cast<int>(m_flags & (EmSyncFlags::canRead | EmSyncFlags::mustRead));
    }

    virtual bool isPendingWrite() const {
        return 0 != static_cast<int>(m_flags & EmSyncFlags::_pendingWrite);
    }

    virtual void setPendingWrite(bool newStatus) {
        if (newStatus) {
            if (!readOnly()) {
                m_flags |= EmSyncFlags::_pendingWrite;
            }
        } else {
            m_flags &= ~EmSyncFlags::_pendingWrite;
        }
    }

    /* TODO
    virtual void setValueChanged(bool newStatus) {
        if (newStatus) {
            m_flags |= EmSyncFlags::_valueChanged;
            // Reset eventual pending write!
            m_flags &= ~EmSyncFlags::_pendingWrite;
        } else {
            m_flags &= ~EmSyncFlags::_valueChanged;
        }
    }
    */
   
    virtual bool isFirstRead() const {
        return 0 != static_cast<int>(m_flags & EmSyncFlags::_firstRead);
    }

    virtual void setFirstRead(bool firstRead) {
        if (firstRead) {
            m_flags |= EmSyncFlags::_firstRead;
        } else {
            m_flags &= ~EmSyncFlags::_firstRead;
        }
    }

protected:
    virtual bool setCurrentValue_(const T& currentValue) {
        // Read only item?
        if (!readOnly()) {
            if (!this->setValue(currentValue)) {
                setPendingWrite(true);
                return false;
            }
        }
        return true;
    }

    EmSyncFlags m_flags;
};


// This is tha base abstract class that keeps multiple instances of EmSyncValue synchronized.
template <class EmSyncItemOfT, class T>
class EmSyncValues: public EmUpdatable {
public:
    EmSyncValues() = default;
    virtual ~EmSyncValues() = default;

    virtual EmIteratorSession<EmSyncItemOfT> iterator() = 0;

    virtual void update() override {
        doSync();
    }

    virtual EmGetValueResult getValue(T& value) const {
        if (value == m_currentValue) {
            return EmGetValueResult::succeedEqualValue;
        }
        value = m_currentValue;
        return EmGetValueResult::succeedNotEqualValue;
    }

    virtual bool setValue(const T& value, bool doSyncNow) {
        // Set pending write for all items that can be written
        {
            EmIteratorSession<EmSyncItemOfT> it = iterator();
            // NOTE: set the value while holding the iterator session lock, so a 'doSync'
            //       running in another task cannot overwrite it while iterating.
            m_currentValue = value;
            EmSyncItemOfT* pItem = nullptr;
            while (it.next(pItem)) {
                pItem->setPendingWrite(true);
            }
        }
        // Synch requested?
        if (doSyncNow) {
            return doSync();
        }
        return true;
    }

    virtual bool doSync() {
        EmIteratorSession<EmSyncItemOfT> it = iterator();
        EmSyncItemOfT* pItem = nullptr;
        while (it.next(pItem)) {
            switch (pItem->checkNewValue(this->m_currentValue)) {
                case CheckNewValueResult::valueChanged:
                    // First changed value found: lets write all the others! 
                    return updateToNewValue_(it, pItem);
                case CheckNewValueResult::mustReadFailed:
                    // A "must read" value failed to read, cannot proceed with synch!
                    return false;
                case CheckNewValueResult::pendingWrite:
                    // An "old" pending write
                    pItem->doPendingWrite(this->m_currentValue);
                    break;
                case CheckNewValueResult::noChange:
                    break;
            }
        }
        return true;
    }

protected:
    virtual bool updateToNewValue_(EmIterator<EmSyncItemOfT>& it, 
                                   EmSyncItemOfT* pUpdatedItem) {
        bool res = true;
        EmSyncItemOfT* pItem = nullptr;
        it.reset();
        while (it.next(pItem)) {
            // Value item that gave this new value?
            if (pUpdatedItem != pItem) {
                if (!pItem->setCurrentValue_(this->m_currentValue)) {
                    res = false;
                }
            }
        }
        return res;
    }

    T m_currentValue;
};

// The simple array priority based values synchronization class.
// The values order is set as the priority, the first that
// changes sets other values.
// NOTE:
// This class has a single iterator so it does NOT support concurrency.
template <class EmSyncItemOfT, class T, uint8_t size>
class EmSimpleSyncValue: public EmSyncValues<EmSyncItemOfT, T> {
public:
    EmSimpleSyncValue(EmSyncItemOfT* firstItem, ...) 
     : m_iterator(m_items, size) {
        m_items[0] = firstItem;
        va_list args;
        va_start(args, firstItem);
        for(uint8_t i=1; i < size; i++) {
            m_items[i] = va_arg(args, EmSyncItemOfT*);
        }
        va_end(args);
    }

    virtual ~EmSimpleSyncValue() = default;

    virtual EmIteratorSession<EmSyncItemOfT> iterator() override {
        return EmIteratorSession(m_iterator, m_mutex);
    }

protected:
    EmSyncItemOfT* m_items[size];
    EmArrayIterator<EmSyncItemOfT> m_iterator;
    EmMutex m_mutex;
};

#endif