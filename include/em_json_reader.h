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

    EmJsonValueType getValueType(const char* key, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        return getValueType_(key, nullptr, scope);
    }
    EmJsonValueType getValueType(const char* key, EmJsonStringView& strView, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        return getValueType_(key, &strView, scope);
    }

    bool getString(const char* key, char* dest, size_t destMaxLen, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getString(const char* key, EmStringBase& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        return getString(key, dest.buffer(), dest.capacity(), scope);
    }
    template<typename T>
    bool getInt(const char* key, T& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getBool(const char* key, bool& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const; 
    bool getFloat(const char* key, float& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getDouble(const char* key, double& outValue, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getTagValue(const char* key, EmTagValue& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    template<typename T>
    bool getEpoch(const char* key, EmEpochBase<T>& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;

    // Get the object item as string (e.g. an array will be returned as the entire array string)
    bool getItemAsString(const char* key, char* dest, size_t destMaxLen, EmJsonValueType& type, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getItemAsString(const char* key, EmStringBase& dest, EmJsonValueType& type, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        return getItemAsString(key, dest.buffer(), dest.capacity(), type, scope);
    }
    
    bool getNestedObject(const char* parentKey,
                         EmJsonInnerObj& outObject,
                         const EmJsonInnerObj& parentScope = EmJsonInnerObj()) const;

    bool getNestedArray(const char* parentKey, 
                        EmJsonInnerObj& outArray, 
                        const EmJsonInnerObj& parentScope = EmJsonInnerObj()) const;

    size_t getIntArray(int32_t* destArray, size_t maxSize, const EmJsonInnerObj& arrayScope = EmJsonInnerObj()) const {
        if (!destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachArrayInteger<int32_t>(arrayScope, [destArray, maxSize, &count](int32_t value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // Extract JSON array into a C float/double array
    size_t getFloatArray(float* destArray, size_t maxSize, const EmJsonInnerObj& arrayScope = EmJsonInnerObj()) const {
        if (!destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachArrayFloat<float>(arrayScope, [destArray, maxSize, &count](float value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // Extract JSON array into a C boolean array
    size_t getBoolArray(bool* destArray, size_t maxSize, const EmJsonInnerObj& arrayScope = EmJsonInnerObj()) const {
        if (!destArray || maxSize == 0) return 0;

        size_t count = 0;
        forEachArrayBool(arrayScope, [destArray, maxSize, &count](bool value) -> bool {
            if (count < maxSize) {
                destArray[count++] = value;
            }
            return (count < maxSize);
        });
        return count; // Returns the total number of items actually extracted
    }

    // Extract JSON array of strings into a 2D C character array (Array of strings)
    // Example: char myStrings[5][16]; -> destArray = &myStrings[0][0], maxStrings = 5, stringBufferSize = 16
    size_t getStringArray(char* destArray, size_t maxStrings, size_t stringBufferSize, const EmJsonInnerObj& arrayScope = EmJsonInnerObj()) const {
        if (!destArray || maxStrings == 0 || stringBufferSize == 0) return 0;

        size_t count = 0;
        forEachArrayString_(arrayScope, [destArray, maxStrings, stringBufferSize, &count](EmJsonStringView strView) -> bool {
            if (count < maxStrings) {
                // Calculate pointer location for current row: destArray[count]
                char* targetRow = destArray + (count * stringBufferSize);
                size_t copyLen = MIN(strView.length, stringBufferSize-1);
                memcpy(targetRow, strView.data, copyLen);
                targetRow[copyLen] = '\0';

                count++;
            }
            return (count < maxStrings);
        });
        return count; // Returns the total number of items actually extracted
    }
    template<size_t strCount, size_t strCapacity>
    size_t getStringArray(EmStringArray<strCount, strCapacity>& strings, const EmJsonInnerObj& arrayScope = EmJsonInnerObj()) const {
        return getStringArray(strings.buffer(), strCount, strCapacity+1, arrayScope);
    }
    

    // Iterate all array elements
	//
    // Callback: bool callback(const EmJsonInnerObj& element)
    // If callback returns false iteration is stopped.
    // Returns true if full iteration completed or false if callback requested stop
    // Example:
    //    const char* json ="["
    //        "{"
    //            "\"msg\":\"hello \\\"world\\\"\""
    //        "}, 123,"
    //        "{"
    //            "\"msg\":\"I am here again!\""
    //        "}, true,"
    //        "{"
    //            "\"msg\":\"last object in my array\""
    //        "}, null"
    //        "]";
    //    EmJsonReader reader(json);
    //    int count = 0;
    //    // Only get array elements of type object!
    //    reader.forEachRootArrayObject([&count, reader](const EmJsonInnerObj& elementScope) -> bool {
    //            EmStringL str;
    //            reader.getString("msg", str, elementScope);
    //            count++;
    //            return true; // Continue elements iteration!
    //        });
    template<typename F>
    bool forEachArrayElement(const EmJsonInnerObj& arrayScope, F callback) const;

    template<typename F>
    bool forEachRootArrayElement(F callback) const {
        return forEachArrayElement(EmJsonInnerObj(), callback);
    }

    // Iterate array elements of object type
    template<typename F>
    bool forEachArrayObject(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            if (!m_jsonStr || m_jsonStr[element.startIdx] != '{') {
                // Not an object, continue iteration but skip callback
                return true;
            }
            return callback(element);
        });
    }
    template<typename F>
    bool forEachRootArrayObject(F callback) const {
        return forEachArrayObject(EmJsonInnerObj(), callback);
    }

    // Iterate array elements of array type
    template<typename F> 
    bool forEachArrayArray(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            if (m_jsonStr[element.startIdx] != '[') {
                // Not an array, continue iteration but skip callback
                return true;
            }
            return callback(element);
        });
    }
    template<typename F>
    bool forEachRootArrayArray(F callback) const {
        return forEachArrayArray(EmJsonInnerObj(), callback);
    }

    // Iterate array elements of string type
    template<typename F>
    bool forEachArrayString(const EmJsonInnerObj& arrayScope, EmStringBase& strBuf, F callback) const {
        return forEachArrayString_(arrayScope, [this, callback, &strBuf](EmJsonStringView strView) {
            strBuf.set(strView.data, strView.length);
            return callback(strBuf.c_str());
        });
    }
    template<typename F>
    bool forEachRootArrayString(EmStringBase& strBuf, F callback) const {
        return forEachArrayString(EmJsonInnerObj(), strBuf, callback);
    }

    // Iterate array elements of boolean type
    template<typename F>
    bool forEachArrayBool(const EmJsonInnerObj& arrayScope, F callback) const{
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            bool value;
            if (!elementToBool_(element, value)) {
                // Not a bool, continue iteration but skip callback
                return true;
            }
            return callback(value);
        });
    }
    template<typename F>
    bool forEachRootArrayBool(F callback) const {
        return forEachArrayBool(EmJsonInnerObj(), callback);
    }

    // Iterate array elements of integer type
    template<typename T, typename F>
    bool forEachArrayInteger(const EmJsonInnerObj& arrayScope, F callback) const{
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            T value;
            if (!elementToInteger_(element, value)) {
                // Not an integer, continue iteration but skip callback
                return true;
            }
            return callback(value);
        });
    }
    template<typename F>
    bool forEachRootArrayInteger(F callback) const {
        return forEachArrayInteger(EmJsonInnerObj(), callback);
    }

    // Iterate array elements of floating point type
    template<typename T, typename F>
    bool forEachArrayFloat(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) -> bool {
            T value;
            if (!elementToFloat_(element, value)) {
                // Not an float, continue iteration but skip callback
                return true;
            }
            return callback(value);
        });
    }
    template<typename F>
    bool forEachRootArrayFloat(F callback) const {
        return forEachArrayFloat(EmJsonInnerObj(), callback);
    }

    // Find a member of an object identified by its key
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
    bool findRootObjectMember(const char* key, F callback) const {
        return findObjectMember(key, EmJsonInnerObj(), callback);
    }

    // Iterates all object keys
    //
    // Example:
    //   EmJsonReader jsonReader(payload);        
    //   jsonReader.forEachRootObjectKey([&iotInterface, &jsonReader](const char* key) -> bool {
    //        // Get out a float value of this key
    //        float value;
    //        if (jsonReader.getFloat(key, value) &&
    //            // To something with this value                
    //        } else {
    //            // Cannot get float value out of this key!
    //        }       
    //        return true; // Move to next key
    //    });
    template<typename F>
    bool forEachObjectKey(const EmJsonInnerObj& objectScope, EmStringBase& keyBuf, F callback) const {
        return forEachObjectMember(objectScope, [&keyBuf, &callback](EmJsonStringView keyView, const char* /*valuePtr*/) {
            keyBuf.set(keyView.data, keyView.length);
            return callback(keyBuf.c_str());
    });
}
    // Iterates all root object keys
    template<typename F>
    bool forEachRootObjectKey(EmStringBase& keyBuf, F callback) const {
        return forEachObjectKey(getRootScope_(), keyBuf, callback);
    }

    // Iterates all object members
    template<typename F>
    bool forEachObjectMember(const EmJsonInnerObj& objectScope, F callback) const;

    // Iterates all root object members
    template<typename F>
    bool forEachRootObjectMember(F callback) const {
        return forEachObjectMember(getRootScope_(), callback);
    }

protected:
    EmJsonInnerObj getRootScope_() const {
        return EmJsonInnerObj(0, m_jsonLen - 1);
    }

    EmJsonValueType getValueType_(const char* key, EmJsonStringView* strView, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;

    template<typename F>
    bool forEachArrayString_(const EmJsonInnerObj& arrayScope, F callback) const {
        return forEachArrayElement(arrayScope, [this, callback](const EmJsonInnerObj& element) {
            EmJsonStringView strView;
            if (!elementToStringView_(element, strView.data, strView.length)) {
                // Not a string, continue iteration but skip callback
                return true;
            }
            return callback(strView);
        });
    }

    bool findMatchingScope_(const char* startPtr,
                            char openChar,
                            char closeChar,
                            EmJsonInnerObj& outScope) const;

    // String view helper (zero-copy)
    bool elementToStringView_(const EmJsonInnerObj& element,
                              const char*& ptr,
                              size_t& len) const {
        if (!m_jsonStr || m_jsonStr[element.startIdx] != '"') {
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
        if (!m_jsonStr) {
            return false;
        }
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
        if (!m_jsonStr) {
            return false;
        }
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
        if (!m_jsonStr) {
            return false;
        }
        const char* ptr = m_jsonStr + element.startIdx;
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
bool EmJsonReader::getInt(const char* key, T& outValue, const EmJsonInnerObj& scope) const {
    bool success = false;

    findObjectMember(key, scope, [&](const char* valuePtr) {
            char* endPtr = nullptr;
            long value = strtol(valuePtr, &endPtr, 10);
            if (endPtr == valuePtr) {
                return;
            }
            while (*endPtr == ' ' ||
                   *endPtr == '\t' ||
                   *endPtr == '\r' ||
                   *endPtr == '\n') {
                ++endPtr;
            }

            if (*endPtr != ',' &&
                *endPtr != '}' &&
                *endPtr != ']') {
                return;
            }

            outValue =static_cast<T>(value);
            success = true;
        });

    return success;
}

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
    if (!m_jsonStr) {
        return false;
    }

    const EmJsonInnerObj actualScope = arrayScope.isValid() ? arrayScope : getRootScope_();

    size_t pos = actualScope.startIdx + 1; // skip '['
    while (pos < actualScope.endIdx) {
        // Skip whitespace and commas
        pos += strspn(m_jsonStr + pos, " \t\r\n,");

        if (pos >= actualScope.endIdx) {
            break;
        }

        EmJsonInnerObj element;
        element.startIdx = pos;

        // STRING?
        if (m_jsonStr[pos] == '"') {
            ++pos;
            bool escaped = false;
            while (pos <= actualScope.endIdx) {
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
            while (pos <= actualScope.endIdx &&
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
        while (pos < actualScope.endIdx &&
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
    if (!m_jsonStr || !objectScope.isValid()) {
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