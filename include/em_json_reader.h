#ifndef __EM_JSON_READER_H
#define __EM_JSON_READER_H

#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cctype>

#include "em_epoch.h"
#include "em_string.h"
#include "em_tag_value.h"

// The tag value type
enum class EmJsonValueType: uint8_t {
    Undefined = 0,
    Null = 1,
    Bool = 2,
    Integer = 3,
    Real = 4,
    String = 5,
    Timestamp = 6,
    Object = 7,
    Array = 8
};

struct EmJsonInnerObj {
    size_t startIdx;
    size_t endIdx;

    EmJsonInnerObj() : startIdx(SIZE_MAX), endIdx(SIZE_MAX) {}
    EmJsonInnerObj(size_t start, size_t end) : startIdx(start), endIdx(end) {}

    bool isValid() const {
        return startIdx != SIZE_MAX &&
               endIdx   != SIZE_MAX &&
               endIdx >= startIdx;
    }
};

struct EmJsonStringView {
    const char* data = nullptr;
    size_t length = 0;
};


// This is a tiny JSON reader that can extract values from a JSON string without using ArduinoJson or any other library.
// This is not perfect nor complete Json handling class, but it is sufficient for our needs to extract values from
// a JSON string without allocating memory on the heap.
class EmJsonReader {
public:
    EmJsonReader(const char* jsonStr)
     : m_jsonStr(jsonStr), m_jsonLen(0) {
        if (m_jsonStr) {
            m_jsonLen = strlen(m_jsonStr);
        }
    }
    EmJsonReader(const EmStringBase& jsonStr)
     : EmJsonReader(jsonStr.c_str()) {}

    EmJsonValueType getValueType(const char* key, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;

    bool getString(const char* key, char* dest, size_t destMaxLen, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getString(const char* key, EmStringBase& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        return getString(key, dest.buffer(), dest.capacity(), scope);
    }
    bool getBool(const char* key, bool& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const; 
    bool getInt(const char* key, int32_t& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getFloat(const char* key, float& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getDouble(const char* key, double& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getTagValue(const char* key, EmTagValue& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    template<typename T>
    bool getEpoch(const char* key, EmEpochBase<T>& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;

    bool getNestedObject(const char* parentKey,
                         EmJsonInnerObj& outDict,
                         const EmJsonInnerObj& parentScope = EmJsonInnerObj()) const;

    bool getNestedArray(const char* parentKey, 
                        EmJsonInnerObj& outArray, 
                        const EmJsonInnerObj& parentScope = EmJsonInnerObj()) const;

    size_t getIntArray(const EmJsonInnerObj& arrayScope, int32_t* destArray, size_t maxSize) const {
        if (!arrayScope.isValid() || !destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachInteger<int32_t>(arrayScope, [destArray, maxSize, &count](int32_t value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // Extract JSON array into a C float/double array
    size_t getFloatArray(const EmJsonInnerObj& arrayScope, float* destArray, size_t maxSize) const {
        if (!arrayScope.isValid() || !destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachFloat<float>(arrayScope, [destArray, maxSize, &count](float value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // 3. Extract JSON array into a C boolean array
    size_t getBoolArray(const EmJsonInnerObj& arrayScope, bool* destArray, size_t maxSize) const {
        if (!arrayScope.isValid() || !destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachBool(arrayScope, [destArray, maxSize, &count](bool value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // 4. Extract JSON array of strings into a 2D C character array (Array of strings)
    // Example: char myStrings[5][16]; -> maxSize = 5, strMaxLen = 16
    size_t getStringArray(const EmJsonInnerObj& arrayScope, char* destArray, size_t maxSize, size_t strMaxLen) const {
        if (!arrayScope.isValid() || !destArray || maxSize == 0 || strMaxLen == 0) return 0;

        size_t count = 0;
        forEachString(arrayScope, [destArray, maxSize, strMaxLen, &count](EmJsonStringView strView) -> bool {
            if (count < maxSize) {
                // Calculate pointer location for current row: destArray[count]
                char* targetRow = destArray + (count * strMaxLen);
                size_t copyLen = MIN(strView.length, strMaxLen-1);
                memcpy(targetRow, strView.data, copyLen);
                targetRow[copyLen] = '\0';

                count++;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // Iterate all array elements
	//
    // Callback: bool callback(const EmJsonInnerObj& element)
    // If callback returns false iteration is stopped.
    // Returns true if full iteration completed or false if callback requested stop
    template<typename F>
    bool forEachArrayElement(const EmJsonInnerObj& arrayScope, F callback) const;

    // Iterate object elements
    template<typename F>
    bool forEachObject(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            if (m_jsonStr[element.startIdx] != '{') {
                return true;
            }
            return callback(element);
        });
    }

    // Iterate nested arrays
    template<typename F> 
    bool forEachArray(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            if (m_jsonStr[element.startIdx] != '[') {
                return true;
            }
            return callback(element);
        });
    }

    // Iterate strings
    template<typename F>
    bool forEachString(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) {
            EmJsonStringView str;
            if (!elementToStringView_(element, str.data, str.length)) {
                return true;
            }
            return callback(str);
        });
    }

    // Iterate booleans
    template<typename F>
    bool forEachBool(const EmJsonInnerObj& arrayScope, F callback) const{
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            bool value;
            if (!elementToBool_(element, value)) {
                return true;
            }
            return callback(value);
        });
    }

    // Iterate integers
    template<typename T, typename F>
    bool forEachInteger(const EmJsonInnerObj& arrayScope, F callback) const{
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            T value;
            if (!elementToInteger_(element, value)) {
                return true;
            }
            return callback(value);
        });
    }

    // Iterate floating point
    template<typename T, typename F>
    bool forEachFloat(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            T value;
            if (!elementToFloat_(element, value)) {
                return true;
            }
            return callback(value);
        });
    }

    template<typename F>
    bool findObjectMember(const char* key, const EmJsonInnerObj& scope, F callback) const {
        bool found = false;
        const size_t keyLen = strlen(key);
        const EmJsonInnerObj actualScope = scope.isValid() ? scope : getRootScope_();
        forEachObjectMember(actualScope, [&, key](EmJsonStringView keyView, const char* valuePtr) -> bool {
            if (keyView.length != keyLen) {
                // Move to next member
                return true;
            }
            if (strncmp(keyView.data, key, keyLen) != 0) {
                // Move to next member
                return true;
            }
            found = true;
            callback(valuePtr);
            return false; // stop iteration
        });
        return found;
    }

    template<typename F>
    bool forEachObjectMember(const EmJsonInnerObj& objectScope, F callback) const;

protected:
    EmJsonInnerObj getRootScope_() const {
        return EmJsonInnerObj(0, m_jsonLen - 1);
    }

    bool findMatchingScope_(const char* startPtr,
                            char openChar,
                            char closeChar,
                            EmJsonInnerObj& outScope) const;

    // String view helper (zero-copy)
    bool elementToStringView_(const EmJsonInnerObj& element,
                              const char*& ptr,
                              size_t& len) const {
        if (m_jsonStr[element.startIdx] != '"') {
            return false;
        }

        ptr = m_jsonStr + element.startIdx + 1;

        len =
            element.endIdx -
            element.startIdx -
            1;

        return true;
    }

    bool extractStringView_(const char* jsonString, EmJsonStringView& view) const {
        if (!jsonString || *jsonString != '"') {
            return false;
        }

        bool escaped = false;
        const char* endQuote = nullptr;
        const char* jsonEnd = m_jsonStr + m_jsonLen;

        for (const char* p = jsonString + 1; p < jsonEnd; ++p) {
            if (!escaped && *p == '"') {
                endQuote = p;
                break;
            }
            if (escaped) {
                escaped = false;
            }
            else if (*p == '\\') {
                escaped = true;
            }
        }

        if (!endQuote) {
            return false;
        }

        view.data = jsonString + 1;
        view.length = endQuote - view.data;

        return true;
    }

    bool elementToBool_(const EmJsonInnerObj& element, bool& value) const {
        const char* ptr = m_jsonStr + element.startIdx;
        if (strncmp(ptr, "true", 4) == 0 &&
            isJsonDelimiter_(ptr[4])) {
            value = true;
            return true;
        }
        if (strncmp(ptr, "false", 5) == 0 &&
            isJsonDelimiter_(ptr[5])) {
            value = false;
            return true;
        }
        return false;
    }

    template<typename T>
    bool elementToInteger_(const EmJsonInnerObj& element,
                           T& value) const {
        const char* ptr = m_jsonStr + element.startIdx;
        char* endPtr = NULL;
        long v = strtol(ptr, &endPtr, 10);
        
        // Avoid cases like "123abc" to return true!
        const char* expectedEnd = m_jsonStr + element.endIdx + 1;
        if (endPtr != expectedEnd) {
            return false;
        }

        value = static_cast<T>(v);
        return true;
    }

    template<typename T>
    bool elementToFloat_(const EmJsonInnerObj& element,
                         T& value) const {
        const char* ptr =
            m_jsonStr + element.startIdx;
        char* endPtr = NULL;
        double v = strtod(ptr, &endPtr);
        
        // Avoid cases like "12.3abc" to return true!
        const char* expectedEnd = m_jsonStr + element.endIdx + 1;
        if (endPtr != expectedEnd) {
            return false;
        }
        value = static_cast<T>(v);
        return true;
    }

    bool isTimestampString_(const EmJsonStringView& view) const {
        return view.length >= 10 &&
            isdigit(static_cast<unsigned char>(view.data[0])) &&
            isdigit(static_cast<unsigned char>(view.data[1])) &&
            isdigit(static_cast<unsigned char>(view.data[2])) &&
            isdigit(static_cast<unsigned char>(view.data[3])) &&
            view.data[4] == '-' &&
            isdigit(static_cast<unsigned char>(view.data[5])) &&
            isdigit(static_cast<unsigned char>(view.data[6])) &&
            view.data[7] == '-' &&
            isdigit(static_cast<unsigned char>(view.data[8])) &&
            isdigit(static_cast<unsigned char>(view.data[9]));
    }

    static int parse2Digits_(const char* p) {
        return (p[0] - '0') * 10 + (p[1] - '0');
    }    

    static bool isJsonDelimiter_(char c) {
        return c == ',' ||
            c == '}' ||
            c == ']' ||
            c == '\0' ||
            c == ' '  ||
            c == '\t' ||
            c == '\r' ||
            c == '\n';
    }    

    // Member vars
    const char* m_jsonStr;
    size_t m_jsonLen;
};

// INLINE IMPLEMENTATIONS
template<typename T>
inline bool EmJsonReader::getEpoch(const char* key, EmEpochBase<T>& dest, const EmJsonInnerObj& scope) const {
    bool success = false;
    findObjectMember(key, scope, [&](const char* valptr) {
        if (*valptr != '"') {
            return;
        }
        EmJsonStringView view;
        if (!extractStringView_(valptr, view)) {
            return;
        }

        if (!isTimestampString_(view)) {
            return;
        }

        const char* ts = view.data;

        int year = (ts[0] - '0') * 1000 +
                   (ts[1] - '0') * 100 +
                   (ts[2] - '0') * 10 +
                   (ts[3] - '0');

        int month = parse2Digits_(&ts[5]);

        int day = parse2Digits_(&ts[8]);

        int hour = 0;
        int minute = 0;
        int second = 0;

        //
        // Optional time part:
        // YYYY-MM-DDTHH:MM:SS
        // YYYY-MM-DD HH:MM:SS
        //
        if (view.length >= 19 && (ts[10] == 'T' || ts[10] == ' ')) {
            hour = parse2Digits_(&ts[11]);
            minute = parse2Digits_(&ts[14]);
            second = parse2Digits_(&ts[17]);
        }

        if (year < 1970 ||
            month < 1 ||
            month > 12 ||
            day < 1 ||
            day > 31 ||
            hour > 23 ||
            minute > 59 ||
            second > 60)
        {
            return;
        }

        if (month < 3) {
            month += 12;
            year -= 1;
        }

        T daysSinceEpoch =
            day +
            (153 * month - 457) / 5 +
            365 * year +
            (year / 4) -
            (year / 100) +
            (year / 400) -
            719469;

        dest.value = (T)(daysSinceEpoch * 86400) +
                        (hour * 3600) +
                        (minute * 60) +
                        second;
        success = true;
    });
    return success;
}

template<typename F>
inline bool EmJsonReader::forEachArrayElement(const EmJsonInnerObj& arrayScope, F callback) const {
    if (!arrayScope.isValid()) {
        return true;
    }

    size_t pos = arrayScope.startIdx + 1; // skip '['
    while (pos < arrayScope.endIdx) {
        // Skip whitespace and commas
        pos += strspn(m_jsonStr + pos, " \t\r\n,");

        if (pos >= arrayScope.endIdx) {
            break;
        }

        EmJsonInnerObj element;
        element.startIdx = pos;

        // STRING?
        if (m_jsonStr[pos] == '"') {
            ++pos;
            bool escaped = false;
            while (pos <= arrayScope.endIdx) {
                const char c = m_jsonStr[pos];
                if (!escaped && c == '"') {
                    element.endIdx = pos;
                    if (!callback(element)) {
                        return false;
                    }
                    ++pos;
                    break;
                }
                if (escaped) {
                    escaped = false;
                }
                else if (c == '\\') {
                    escaped = true;
                }
                ++pos;
            }
            continue;
        }

        // OBJECT OR ARRAY?
        if (m_jsonStr[pos] == '{' ||
            m_jsonStr[pos] == '[') {
            const char openChar =
                m_jsonStr[pos];

            const char closeChar = (openChar == '{') ? '}' : ']';
            int nesting = 1;
            bool inString = false;
            bool escaped = false;
            ++pos;
            while (pos <= arrayScope.endIdx &&
                    nesting > 0) {
                const char c = m_jsonStr[pos];
                if (inString) {
                    if (!escaped && c == '"') {
                        inString = false;
                    }
                    if (escaped) {
                        escaped = false;
                    }
                    else if (c == '\\') {
                        escaped = true;
                    }
                }
                else {
                    if (c == '"') {
                        inString = true;
                    }
                    else if (c == openChar) {
                        ++nesting;
                    }
                    else if (c == closeChar) {
                        --nesting;
                    }
                }
                ++pos;
            }
            if (nesting != 0) {
                return false; // malformed json
            }
            element.endIdx = pos - 1;
            if (!callback(element)) {
                return false;
            }
            continue;
        }

        // NUMBER / TRUE / FALSE / NULL
        while (pos < arrayScope.endIdx &&
                m_jsonStr[pos] != ',' &&
                m_jsonStr[pos] != ']') {
            ++pos;
        }

        element.endIdx = pos - 1;

        if (!callback(element)) {
            return false;
        }
    }
    return true;
}

template<typename F>
inline bool EmJsonReader::forEachObjectMember(const EmJsonInnerObj& objectScope, F callback) const {
    if (!objectScope.isValid()) {
        return true;
    }

    size_t pos = objectScope.startIdx + 1; // skip '{'

    while (pos < objectScope.endIdx) {
        // Skip whitespace and commas
        pos += strspn(m_jsonStr + pos, " \t\r\n,");
        if (pos >= objectScope.endIdx) {
            break;
        }
        // Every member must start with a key string
        if (m_jsonStr[pos] != '"') {
            return false;
        }
        EmJsonStringView keyView;
        if (!extractStringView_(m_jsonStr + pos, keyView)) {
            return false;
        }

        const char* endQuote = keyView.data + keyView.length;
        pos = (endQuote - m_jsonStr) + 1;

        // Skip whitespace
        pos += strspn(m_jsonStr + pos, " \t\r\n");

        // Expect colon
        if (pos >= objectScope.endIdx || m_jsonStr[pos] != ':') {
            return false;
        }
        ++pos;

        // Skip whitespace before value
        pos += strspn(m_jsonStr + pos, " \t\r\n");
        const char* valuePtr = m_jsonStr + pos;
        if (!callback(keyView, valuePtr)) {
            return false;
        }

        // Skip the value itself to reach the next member.
        if (*valuePtr == '{') {
            EmJsonInnerObj obj;
            if (!findMatchingScope_(valuePtr, '{', '}', obj)) {
                return false;
            }
            pos = obj.endIdx + 1;
        }
        else if (*valuePtr == '[') {
            EmJsonInnerObj array;
            if (!findMatchingScope_(valuePtr, '[', ']', array)) {
                return false;
            }
            pos = array.endIdx + 1;
        }
        else if (*valuePtr == '"') {
            EmJsonStringView str;
            if (!extractStringView_(valuePtr, str)) {
                return false;
            }

            pos = (str.data - m_jsonStr) + str.length + 1;
        } else {
            // primitive: number/bool/null
            while (pos < objectScope.endIdx && m_jsonStr[pos] != ',' && m_jsonStr[pos] != '}') {
                ++pos;
            }
        }
    }
    return true;
}

#endif // __EM_JSON_READER_H