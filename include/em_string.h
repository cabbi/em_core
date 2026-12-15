#ifndef __EM_STRING__H_
#define __EM_STRING__H_

#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <stdio.h> 
#include <time.h>
#include <ctype.h>

#include "em_defs.h"
#ifdef EM_STD_LIB
#include <functional> // std::hash specialization below
#endif
#include "em_epoch.h"
#include "em_optional.h"


// Pre-allocated architecture sizes. 
template<size_t Capacity> class EmString;
#define EMSTRING_CAPACITY_XXS 8
#define EMSTRING_CAPACITY_XS 16
#define EMSTRING_CAPACITY_S 32
#define EMSTRING_CAPACITY_M 128
#define EMSTRING_CAPACITY_L 512
#define EMSTRING_CAPACITY_XL 1024
#define EMSTRING_CAPACITY_XXL 2028
using EmStringXXS  = EmString<EMSTRING_CAPACITY_XXS>;
using EmStringXS   = EmString<EMSTRING_CAPACITY_XS>;
using EmStringS    = EmString<EMSTRING_CAPACITY_S>;
using EmStringM    = EmString<EMSTRING_CAPACITY_M>;
using EmStringL    = EmString<EMSTRING_CAPACITY_L>;    
using EmStringXL   = EmString<EMSTRING_CAPACITY_XL>;    
using EmStringXXL  = EmString<EMSTRING_CAPACITY_XXL>;    

// Result codes for EmString operations.
enum EmStrResult : uint8_t {
    failure = 0,  // Operation failed
    success = 1,  // Succeeded, full string as result
    partial = 2   // Succeeded, a partial string as result (i.e. buffer too small)
};

// This tiny string class uses a fixed sized buffer and no virtual methods to minimize RAM footprint.
// Capacity is the number of characters, not including the null terminator.
// The internal buffer will be Capacity + 1.
class EmStringBase {
public:
    // Destructor (non-virtual to save Flash and eliminate VTable RAM)
    ~EmStringBase() = default;

    // No copy constructor: a member-wise copy would copy the 'm_buf' pointer, so the copy
    // would share (and outlive) the source buffer. 'EmString<N>' provides a real copy.
    EmStringBase(const EmStringBase& value) = delete;
     
    // This method might NOT copy all content of 'other' in case of too few capacity of 'this'
    EmStringBase& operator=(const EmStringBase& other) = delete;

    // Each string object owns its buffer, no move allowed
    EmStringBase(EmStringBase&&) = delete;

    // Const member vars of this class cannot be re-assigned
    EmStringBase& operator=(EmStringBase&&) = delete;

    // Returns the current length of this string object.
    size_t length() const {
        return strlen(m_buf);
    }

    // Returns the max capacity of this string object.
    // Capacity doesn't include null terminator (i.e. buffer size must be capacity + 1)
    size_t capacity() const {
        return m_capacity;
    }

    // Returns true if string is empty
    bool isEmpty() const {
        return length() == 0;
    }

    // Returns true if string is NOT empty
    bool isNotEmpty() const {
        return !isEmpty();
    }

    // Returns true if string has reached its capacity
    bool isFull() const {
        return length() == capacity();
    }

    // Returns true if string has NOT reached its capacity
    bool isNotFull() const {
        return !isFull();
    }

    // Clears the current string content
    void clear() {
        memset(m_buf, 0, m_capacity+1);
    }

    // Retruns the space left to reach the string capacity
    size_t spaceLeft() {
        return capacity() - length();
    }

    // Sets a new string length.
    //
    // Returns the final length.
    size_t setLen(size_t len) {
        m_buf[MIN(len, capacity())] = 0;
        return length();
    }

    // Reduces the string length.
    //
    // Returns the final length.
    size_t reduceLen(size_t val) {
        m_buf[MAX(0, static_cast<int32_t>(length()-val))] = 0;
        return length();
    }

    // Set the string to a new value. Truncates if the source is too long.
    EmStrResult set(const EmStringBase& value) {
        return set(value.c_str());
    }

    EmStrResult set(const char* value) {
        return set_(m_buf, capacity(), value);
    }
    
    EmStrResult set(const char* value, size_t len) {
        return set_(m_buf, capacity(), value, len);
    }
    
    // Creates a formatted string (i.e. same as 'sprintf').
    const char* format(const char* fmt, ...);

    // Same as 'format' but with a 'va_list' (i.e. same as 'vsprintf').
    // NOTE: it is named 'vformat' (not a 'format' overload) because on RISC-V targets
    //       'va_list' is a 'void*' and an overload would be picked by mistake when
    //       calling 'format(fmt, somePointer)'.
    const char* vformat(const char* fmt, va_list args);

    // Appends a string to current one.
    EmStrResult append(const EmStringBase& str, bool allowPartial = false) {
        return append(str.c_str(), allowPartial);
    }
    EmStrResult append(const char* str, bool allowPartial = false) {
        return append(str, str ? strlen(str) : 0, allowPartial);
    }
    EmStrResult append(const char* data, size_t len, bool allowPartial);

    // Appends a formatted string to current one (i.e. same as 'sprintf').
    EmStrResult appendFormat(bool allowPartial, const char* fmt, ...);
    // Same as 'appendFormat' but with a 'va_list' (see 'vformat' note about naming).
    EmStrResult vappendFormat(bool allowPartial, const char* fmt, va_list args);

    // Converts the string content to an integer.
    // It skips leading spaces or tabs (e.g. '  -123' -> true). 
    // If 'strictParse' is true the parsing will return false if the string  
    // doesn't end with a digit (e.g. '-123abc' -> false) 
    bool toInt(int32_t& value, bool strictParse = true) const;

    // Converts the string content to an unsigned integer.
    // It skips leading spaces or tabs (e.g. '  -123' -> true). 
    // If 'strictParse' is true the parsing will return false if the string  
    // doesn't end with a digit (e.g. '-123abc' -> false) 
    bool toUInt(uint32_t& value, bool strictParse = true) const;

    // Converts the string content to ISO8601 timestamp format (i.e. '%Y-%m-%dT%H:%M:%SZ')
    template<typename T>
    bool toTimestamp(const EmEpochBase<T>& epoch) {
        if (m_capacity < 20) {
            return false; // Not enough space for the timestamp
        }
        struct tm timeinfo;
        time_t epochTime = static_cast<time_t>(epoch.value);
        if (gmtime_r(&epochTime, &timeinfo) == nullptr) {
            return false;
        }
        // Buffer size is capacity + 1 (null terminator)
        return strftime(m_buf, m_capacity + 1, "%Y-%m-%dT%H:%M:%SZ", &timeinfo) > 0;
    }    

    // Gets the string buffer.
    const char* c_str() const {
        return m_buf;
    }

    // Gets the string buffer.
    // Using the string buffer is not safe!
    char* buffer() {
        return m_buf;
    }

    // String compare (i.e. same as 'strcmp').
    int strcmp(const char* value) const {
        return ::strcmp(m_buf, value);
    }

    // String compare (i.e. same as 'strcmp').
    int strncmp(const char* value, size_t maxCount) const {
        return ::strncmp(m_buf, value, maxCount);
    }

    // Checks if the string starts with a specific prefix.
    bool startsWith(const char* prefix) const;

    // Checks if the string ends with a specific suffix.
    bool endsWith(const char* suffix) const;

    // Gets the token at a specific 0-based position, using a separator.
    EmStrResult getToken(size_t tokenIndex, char separator, EmStringBase& out) const {
        return getToken(tokenIndex, separator, out.buffer(), out.capacity());
    }
    EmStrResult getToken(size_t tokenIndex, char separator, char* out, size_t outMaxStrLen) const;

    // Checks if the token at the specified index matches the given token.
    // This version avoids intermediate allocation by comparing the substring directly.
    bool isToken(size_t tokenIndex, char separator, const char* token) const;

    // Extracts a substring from this string into the 'out' parameter.
    // The substring begins at the specified 'beginIndex' and extends to the end.
    // If 'beginIndex' is negative it returns the char starting from end.
    // Returns true on success, false if 'beginIndex' is out of bounds.
    EmStrResult substring(int beginIndex, EmStringBase& out) const {
        return substring(beginIndex, out.buffer(), out.capacity());
    }

    EmStrResult substring(int beginIndex, char* out, size_t outMaxStrLen) const {
        return substring(beginIndex, length(), out, outMaxStrLen);
    }

    // Extracts a substring from this string into the 'out' parameter.
    // The substring begins at 'beginIndex' and extends to the character at index 'endIndex' - 1.
    // If 'beginIndex' and/or 'endIndex' are negative it returns the char starting from end.
    // Returns true on success, false if indices are invalid.
    EmStrResult substring(int beginIndex, int endIndex, EmStringBase& out) const {
        return substring(beginIndex, endIndex, out.buffer(), out.capacity());
    }
    EmStrResult substring(int beginIndex, int endIndex, char* out, size_t outMaxStrLen) const;

    // Finds the first occurrence of a character in the string.
    // Returns the index of the first occurrence, or -1 if not found.
    // Search starts from 'fromIndex'.
    int indexOf(char ch, size_t fromIndex = 0) const;

    // Finds the first occurrence of a substring in the string.
    // Returns the index of the first occurrence, or -1 if not found.
    // Search starts from 'fromIndex'.
    int indexOf(const char* str, size_t fromIndex = 0) const;

    // 'const char*' casting operator.
    explicit operator const char*() const {
        return m_buf;
    }
    
    // Returns the char at the 'i' position or zero if 'i' is out of bounds.
    // If 'i' is negative it returns the char starting from end
    // (e.g. -1 returns the last char of the string).
    // NOTE: we do not define the setter since we cannot "safety" handle 
    //       the out of bounds case. Use 'setAt' instead.
    char operator[](int i) const {
        return normalizeIndex(i) ? m_buf[i] : 0;
    }

    // Sets a char at the 'i' position.
    // NOTE: there is no check that 'i' is over the current string length
    //       (e.g. If string length is 5 and you set the char at index 7, 
    //             you will still have a string of length 5)
    // Returns false if 'i' is out of capacity.
    // NOTE: index 'capacity()' is the null terminator slot so it cannot be set.
    bool setAt(size_t i, char c) {
        if (i >= capacity()) {
            return false;
        }
        m_buf[i] = c;
        return true;
    }

    // Checks and normalize the 'i' position by handling negative number. 
    // If 'i' is negative it returns the char starting from end
    // (e.g. -1 returns the last char of the string).
    // Returns false if 'i' is out of bounds.
    bool normalizeIndex(int& i) const {
        const size_t len = length();
        if (i < 0) {
            i = static_cast<int>(len) + i;
        }
        return (i >= 0 && i < static_cast<int>(len));
    }

    // Equals
    bool equals(const char* value, bool caseSensitive = true) const;
    bool equals(const EmStringBase& value, bool caseSensitive = true) const {
        return equals(value.c_str(), caseSensitive);
    } 

protected:
    static EmStrResult set_(char* buf, 
                            size_t capacity, 
                            const char* value, 
                            EmOptional<size_t> len = EmUndefined());

    // Protected constructor: only derived templated classes can instantiate
    EmStringBase(char* buffer, size_t capacity)
     : m_buf(buffer), m_capacity(capacity) {} 

    // Member vars
    char* const m_buf;
    // Capacity doesn't include null terminator (i.e. buffer size must be capacity + 1)
    const size_t m_capacity; 
};


// The templated string class
template<size_t Capacity>
class EmString : public EmStringBase {
public:
    EmString()
     : EmStringBase(m_storage, Capacity) {
        clear();
    }

    explicit EmString(const char* initValue)
     : EmStringBase(m_storage, Capacity) {
        set(initValue);
    }

    explicit EmString(const char* initValue, size_t maxLen)
     : EmStringBase(m_storage, Capacity) {
        set_(m_storage, capacity(), initValue, maxLen);
    }

    explicit EmString(const EmStringBase& initValue)
     : EmStringBase(m_storage, Capacity) {
        set(initValue.c_str());
    }

    // Copy constructor: the copy gets its own buffer with the same content.
    EmString(const EmString& other)
     : EmStringBase(m_storage, Capacity) {
        set(other.c_str());
    }

    EmString(EmStringBase&& initValue) = delete;

protected:
    char m_storage[Capacity + 1]; // Fixed-size memory block
};

// In case you really cannot live without a dynamically set string
class EmHeapString : public EmStringBase {
public:
    EmHeapString(const char* initValue, size_t maxLen)
     : EmStringBase(new char[maxLen+1], maxLen) {        
        set(initValue);
    }

    EmHeapString(size_t maxLen)
     : EmStringBase(new char[maxLen+1], maxLen){
        clear();
    }

    ~EmHeapString() {
        delete[] m_buf;
    }
};

// A simple string array implementation
template<size_t strCount, size_t strCapacity>
class EmStringArray {
public:    
    EmStringArray() {
        memset(m_storage, 0, sizeof(m_storage));
    }

    // Returns the string content at index (0 based!)
    const char* operator[](size_t index) const {
        if (index >= strCount) {
            return nullptr;
        }
        return m_storage[index];
    }

    // Sets a string value
    bool set(size_t index, const EmStringBase& value) {
        return set(index, value.c_str());
    }

    // Sets a string value
    bool set(size_t index, const char* value) {
        if (index >= strCount) {
            return false;
        }
        if (value == nullptr) {
            m_storage[index][0] = '\0';
            return true;
        }
        strncpy(m_storage[index], value, strCapacity);
        m_storage[index][strCapacity] = '\0';
        // Returns false if the value has been truncated
        return strlen(value) <= strCapacity;
    }

    // Gets a string value
    bool get(size_t index, EmStringBase& value) const {
        if (index >= strCount) {
            return false;
        }
        return value.set(m_storage[index]) == EmStrResult::success;
    }

    // Returns the entire string array buffer
    char* buffer() {
        return &m_storage[0][0];
    }

    // Returns the string buffer at index
    char* buffer(size_t index) {
        if (index >= strCount) {
            return nullptr;
        }
        return &m_storage[index][0];
    }

protected:
    char m_storage[strCount][strCapacity+1]; // Fixed-size memory block
};

inline bool operator==(const EmStringBase& a, const EmStringBase& b) {
    return a.equals(b, true);
}
inline bool operator==(const EmStringBase& a, const char* b) {
    return a.equals(b, true);
}
inline bool operator==(const char* a, const EmStringBase& b) {
    return b.equals(a, true);
}

inline bool operator!=(const EmStringBase& a, const EmStringBase& b) {
    return !a.equals(b, true);
}
inline bool operator!=(const EmStringBase& a, const char* b) {
    return !a.equals(b, true);
}
inline bool operator!=(const char* a, const EmStringBase& b) {
    return !b.equals(a, true);
}

inline bool operator >(const EmStringBase& a, const EmStringBase& b) {
    return strcmp(a.c_str(), b.c_str()) > 0;
}

inline bool operator >=(const EmStringBase& a, const EmStringBase& b) {
    return (a > b) || (a == b);
}

inline bool operator <(const EmStringBase& a, const EmStringBase& b) {
    return !(a > b) && (a != b);
}

inline bool operator <=(const EmStringBase& a, const EmStringBase& b) {
    return !(a > b);
}

// Hash specialization for EmStringBase to be used in unordered containers
namespace std {
    template<>
    struct hash<EmStringBase> {
        size_t operator()(const EmStringBase& s) const noexcept;
    };
}

// FNV-1a hash of a string (32 bit on 32 bit platforms). NOTE: used for NVS long keys, do not change!
size_t calculateHash(const char* str);

// FNV-1a 64 bit hash of a string (i.e. collisions are practically impossible)
uint64_t calculateHash64(const char* str);

#endif // __EM_STRING__H_
