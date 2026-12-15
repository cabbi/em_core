#ifndef __EM_LIST_H__
#define __EM_LIST_H__

#include <stdint.h>
#include <stdarg.h>
#include <stddef.h>
#include "em_iterator.h"

// Defines the result of an iteration callback
enum class EmIterResult : int8_t {
    moveNext = 0, // Default is continue iteration by moving to next list value
    stopSucceed,
    stopFailed,
    removeMoveNext,
    removeStopSucceed,
    removeStopFailed,
};

// Forward declarations
template<class T> class EmList;

// Standalone list node (no virtual functions, minimal RAM footprint)
template<class T>
struct _EmListElement {
    _EmListElement(T* item, bool owns)
        : m_pItem(item), m_pNext(nullptr), m_ownsItem(owns) {}

    ~_EmListElement() {
        if (m_pItem != nullptr && m_ownsItem) {
            delete m_pItem;
        }
    }

    T* m_pItem;
    _EmListElement<T>* m_pNext;
    bool m_ownsItem;
};

// Polymorphic list iterator implementing EmIterator<T>
template<class T>
class EmListIterator : public EmIterator<T> {
public:
    EmListIterator(const EmList<T>& list)
        : m_pList(&list), m_pCurrent(nullptr), m_started(false) {}

    operator T*() const { return item(); }
    T* item() const { return m_pCurrent != nullptr ? m_pCurrent->m_pItem : nullptr; }

    // Reset the iterator to the beginning
    void reset() override {
        m_pCurrent = nullptr;
        m_started = false;
    }

    // Returns true if next item is available, or false if empty or at end
    bool next(T*& pItem) override
    {
        return next_(pItem);
    }
    bool next(const T*& pItem) override
    {
        T* tmp = nullptr;
        const bool res = next_(tmp);
        pItem = tmp;
        return res;
    }

private:
    bool next_(T*& pItem)
    {
        if (!m_started) {
            m_pCurrent = m_pList->m_pFirst;
            m_started = true;
        }
        else if (m_pCurrent != nullptr) {
            m_pCurrent = m_pCurrent->m_pNext;
        }

        if (m_pCurrent != nullptr) {
            pItem = m_pCurrent->m_pItem;
            return true;
        }

        pItem = nullptr;
        return false;
    }

    const EmList<T>* m_pList;
    _EmListElement<T>* m_pCurrent;
    bool m_started;
};

// Items matching & iteration callback prototypes
// NOTE: Arduino platform does not have std::functional definition!
template<class T> using ItemsMatchCb = bool(*)(const T& item1, const T& item2);
template<class T> using IterationCb = EmIterResult(*)(T& item);
template<class T, class V>
using IterationExCb = EmIterResult(*)(T& item, bool isFirst, bool isLast, V* pUserData);

// Default items matching callback function
template<class T>
inline bool defItemsMatch(const T& item1, const T& item2) {
    return item1 == item2;
}

// List implementation
template<class T>
class EmList {
    friend class EmListIterator<T>;
public:
    EmList(ItemsMatchCb<T> itemsMatch = defItemsMatch<T>)
        : m_pFirst(nullptr), m_itemsMatch(itemsMatch) {}

    // Disable copy and move semantics to prevent accidental double-frees
    EmList(const EmList<T>&) = delete;
    EmList(EmList<T>&&) = delete;
    EmList& operator=(const EmList<T>&) = delete;
    EmList& operator=(EmList<T>&&) = delete;

    // NOTE: keep destructor and class without virtual functions to limit RAM footprint
    ~EmList() { clear(); }

    // Returns the first element in the list or nullptr if list is empty
    T* first() const {
        return m_pFirst != nullptr ? m_pFirst->m_pItem : nullptr;
    }

    // Returns the last element in the list or nullptr if list is empty
    T* last() const {
        _EmListElement<T>* lastElem = last_();
        return lastElem != nullptr ? lastElem->m_pItem : nullptr;
    }

    // Helper trait to check if T is copy-constructible without <type_traits> bloat
    template<typename U, typename = decltype(new U(*(const U*)nullptr))>
    static U* _cloneItem(const U& item, int) { return new U(item); }
    template<typename U>
    static U* _cloneItem(const U&, ...) { return nullptr; }

    // Append an element by reference.
    // If 'takeOwnership' is true, creates a heap copy of 'item' (requires copy constructor).
    // Returns false if the item was not added (i.e. 'T' has no copy constructor).
    bool append(const T& item, bool takeOwnership) {
        if (takeOwnership) {
            T* pCopy = _cloneItem<T>(item, 0);
            append_(pCopy, true);
            return pCopy != nullptr;
        }
        append_(const_cast<T*>(&item), false);
        return true;
    }

    // Append an element pointer at the end of the list.
    void append(T* item, bool takeOwnership) {
        append_(item, takeOwnership);
    }

    // Appends an instance that will not be owned (e.g., global/static objects without copy constructors).
    void appendUnowned(T& item) {
        append_(&item, false);
    }

    // Insert an element by reference at the beginning of the list.
    // Returns false if the item was not added (i.e. 'takeOwnership' and 'T' has no copy constructor).
    bool insertFirst(const T& item, bool takeOwnership) {
        if (takeOwnership) {
            T* pCopy = _cloneItem<T>(item, 0);
            if (pCopy == nullptr) {
                return false;
            }
            insertFirst(pCopy, true);
            return true;
        }
        insertFirst(const_cast<T*>(&item), false);
        return true;
    }

    // Insert an element pointer at the beginning of the list.
    void insertFirst(T* item, bool takeOwnership) {
        if (item == nullptr) return;
        _EmListElement<T>* newElem = new _EmListElement<T>(item, takeOwnership);
        newElem->m_pNext = m_pFirst;
        m_pFirst = newElem;
    }

    // Extend this list by appending all elements from another list.
    void extend(const EmList<T>& list, bool takeOwnership) {
        if (this == &list) return;
        _EmListElement<T>* elem = list.m_pFirst;
        while (elem != nullptr) {
            if (elem->m_pItem != nullptr) {
                if (takeOwnership) {
                    append_(_cloneItem<T>(*(elem->m_pItem), 0), true);
                } else {
                    append_(elem->m_pItem, false);
                }
            }
            elem = elem->m_pNext;
        }
    }

    // Extend this list using a variable argument list (last argument MUST be nullptr).
    void extend(bool takeOwnership, T* item, ...) {
        va_list args;
        va_start(args, item);
        vextend(takeOwnership, item, args);
        va_end(args);
    }

    // Extend this list using a va_list (last argument MUST be nullptr).
    // NOTE: named 'vextend' (not an 'extend' overload) since on RISC-V 'va_list' is a 'void*'
    //       and a call like 'extend(false, item, nullptr)' would pick the wrong overload.
    void vextend(bool takeOwnership, T* item, va_list args) {
        if (item == nullptr) return;
        append_(item, takeOwnership);
        T* nextItem = nullptr;
        while ((nextItem = va_arg(args, T*)) != nullptr) {
            append_(nextItem, takeOwnership);
        }
    }

    // Replaces current list elements with elements from 'list'.
    void set(const EmList<T>& list, bool takeOwnership) {
        if (this == &list) return;
        clear();
        extend(list, takeOwnership);
    }

    // Remove the first matching element from the list.
    bool remove(const T& item) {
        _EmListElement<T>* pPrev = nullptr;
        _EmListElement<T>* elem = m_pFirst;
        while (elem != nullptr) {
            if (m_itemsMatch(*(elem->m_pItem), item)) {
                remove_(elem, pPrev);
                return true;
            }
            pPrev = elem;
            elem = elem->m_pNext;
        }
        return false;
    }

    // Remove the first matching element pointer from the list.
    bool remove(const T* item) {
        if (item == nullptr) return false;
        return remove(*item);
    }

    // Remove all elements matching those in 'list'.
    // Returns false if at least one element was not found.
    bool remove(const EmList<T>& list) {
        bool res = true;
        _EmListElement<T>* elem = list.m_pFirst;
        while (elem != nullptr) {
            if (elem->m_pItem != nullptr && !remove(*(elem->m_pItem))) {
                res = false;
            }
            elem = elem->m_pNext;
        }
        return res;
    }

    // Remove the first element of the list.
    void removeFirst() {
        if (m_pFirst != nullptr) {
            remove_(m_pFirst, nullptr);
        }
    }

    // Remove the last element of the list.
    void removeLast() {
        _EmListElement<T>* pPrev = nullptr;
        _EmListElement<T>* elem = m_pFirst;
        if (elem == nullptr) return;

        while (elem->m_pNext != nullptr) {
            pPrev = elem;
            elem = elem->m_pNext;
        }
        remove_(elem, pPrev);
    }

    // Find a matching element in the list, or return nullptr if not found.
    T* find(const T& item) const {
        _EmListElement<T>* elem = m_pFirst;
        while (elem != nullptr) {
            if (m_itemsMatch(*(elem->m_pItem), item)) {
                return elem->m_pItem;
            }
            elem = elem->m_pNext;
        }
        return nullptr;
    }

    T* find(const T* item) const {
        if (item == nullptr) return nullptr;
        return find(*item);
    }

    // Return the number of elements in the list.
    uint16_t count() const {
        uint16_t cnt = 0;
        _EmListElement<T>* elem = m_pFirst;
        while (elem != nullptr) {
            ++cnt;
            elem = elem->m_pNext;
        }
        return cnt;
    }

    bool isEmpty() const { return m_pFirst == nullptr; }
    bool isNotEmpty() const { return !isEmpty(); }

    void clear() {
        _EmListElement<T>* elem = m_pFirst;
        while (elem != nullptr) {
            _EmListElement<T>* next = elem->m_pNext;
            delete elem;
            elem = next;
        }
        m_pFirst = nullptr;
    }

    // Iterate over elements with a simple callback
    EmIterResult forEach(IterationCb<T> iter) {
        if (iter == nullptr) return EmIterResult::stopFailed;
        return forEach_([&](T& item, bool, bool) {
            return iter(item);
        });
    }

    // Iterate over elements with an extended callback (first/last flags + user data)
    template<class V = void>
    EmIterResult forEach(IterationExCb<T, V> iter, V* pUserData = nullptr) {
        if (iter == nullptr) return EmIterResult::stopFailed;
        return forEach_([&](T& item, bool isFirst, bool isLast) {
            return iter(item, isFirst, isLast, pUserData);
        });
    }

    // STL-style range-based for loop support (mutable)
    class Iterator {
    public:
        Iterator(_EmListElement<T>* ptr) : m_ptr(ptr) {}
        T& operator*() const { return *(m_ptr->m_pItem); }
        T* operator->() const { return m_ptr->m_pItem; }
        Iterator& operator++() {
            if (m_ptr != nullptr) m_ptr = m_ptr->m_pNext;
            return *this;
        }
        Iterator operator++(int) {
            Iterator tmp = *this;
            if (m_ptr != nullptr) m_ptr = m_ptr->m_pNext;
            return tmp;
        }
        bool operator==(const Iterator& other) const { return m_ptr == other.m_ptr; }
        bool operator!=(const Iterator& other) const { return m_ptr != other.m_ptr; }
    private:
        _EmListElement<T>* m_ptr;
    };

    // STL-style range-based for loop support (const)
    class ConstIterator {
    public:
        ConstIterator(const _EmListElement<T>* ptr) : m_ptr(ptr) {}
        const T& operator*() const { return *(m_ptr->m_pItem); }
        const T* operator->() const { return m_ptr->m_pItem; }
        ConstIterator& operator++() {
            if (m_ptr != nullptr) m_ptr = m_ptr->m_pNext;
            return *this;
        }
        ConstIterator operator++(int) {
            ConstIterator tmp = *this;
            if (m_ptr != nullptr) m_ptr = m_ptr->m_pNext;
            return tmp;
        }
        bool operator==(const ConstIterator& other) const { return m_ptr == other.m_ptr; }
        bool operator!=(const ConstIterator& other) const { return m_ptr != other.m_ptr; }
    private:
        const _EmListElement<T>* m_ptr;
    };

    Iterator begin() { return Iterator(m_pFirst); }
    Iterator end() { return Iterator(nullptr); }
    ConstIterator begin() const { return ConstIterator(m_pFirst); }
    ConstIterator end() const { return ConstIterator(nullptr); }
    ConstIterator cbegin() const { return ConstIterator(m_pFirst); }
    ConstIterator cend() const { return ConstIterator(nullptr); }


protected:
    void append_(T* pItem, bool takeOwnership) {
        if (pItem == nullptr) {
            return;
        }
        _EmListElement<T>* newElem = new _EmListElement<T>(pItem, takeOwnership);
        _EmListElement<T>* lastElem = last_();
        if (lastElem != nullptr) {
            lastElem->m_pNext = newElem;
        } else {
            m_pFirst = newElem;
        }
    }

    template<class Func>
    EmIterResult forEach_(Func callback) {
        _EmListElement<T>* pPrev = nullptr;
        _EmListElement<T>* pElem = m_pFirst;
        EmIterResult res = EmIterResult::moveNext;
        while (pElem != nullptr) {
            res = callback(*(pElem->m_pItem), pElem == m_pFirst, pElem->m_pNext == nullptr);
            switch (res) {
                case EmIterResult::stopSucceed:
                case EmIterResult::stopFailed:
                    return res;
                case EmIterResult::removeMoveNext:
                    pElem = remove_(pElem, pPrev);
                    break;
                case EmIterResult::removeStopSucceed:
                case EmIterResult::removeStopFailed:
                    remove_(pElem, pPrev);
                    return res;
                default:
                    pPrev = pElem;
                    pElem = pElem->m_pNext;
                    break;
            }
        }
        return res;
    }

    _EmListElement<T>* last_() const {
        _EmListElement<T>* elem = m_pFirst;
        while (elem != nullptr && elem->m_pNext != nullptr) {
            elem = elem->m_pNext;
        }
        return elem;
    }

    _EmListElement<T>* remove_(_EmListElement<T>* elem, _EmListElement<T>* prev) {
        _EmListElement<T>* next = elem->m_pNext;
        if (prev != nullptr) {
            prev->m_pNext = next;
        } else {
            m_pFirst = next;
        }
        delete elem;
        return next;
    }

private:
    _EmListElement<T>* m_pFirst;
    ItemsMatchCb<T> m_itemsMatch;
};


#endif // __EM_LIST_H__
