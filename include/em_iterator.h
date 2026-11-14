#ifndef __EM_ITERATOR_H__
#define __EM_ITERATOR_H__

#include <stddef.h>

// The abstract iterator class.
template<class T> 
class EmIterator {
public:
    virtual ~EmIterator() = default;

    // Returns true if next item is available or false if iterable is empty or end of iteration is reached
    virtual bool next(T*& pItem) = 0;
    virtual bool next(const T*& pItem) = 0;

    // Resets the iterator by starting from begin
    virtual void reset() = 0;
};


template<class T>
class EmArrayIterator : public EmIterator<T> {
public:
    EmArrayIterator(T* const* items, size_t size)
        : m_items(items), m_size(size), m_index(0) {}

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

    // Resets the iterator to the beginning
    void reset() override {
        m_index = 0;
    }

private:
    bool next_(T*& pItem)
    {
        if (m_items != nullptr && m_index < m_size) {
            pItem = m_items[m_index++];
            return true;
        }

        pItem = nullptr;
        return false;
    }

    T* const* m_items;
    size_t m_size;
    size_t m_index;
};


#endif // __EM_ITERATOR_H__
