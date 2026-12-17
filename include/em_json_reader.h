#ifndef __EM_JSON_READER_H
#define __EM_JSON_READER_H

#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cctype>
#include <cerrno>
#include <limits>
#include <type_traits>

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

// Integer type used to parse 'T' (i.e. enums are parsed as their underlying type)
template<typename T, bool IsEnum = std::is_enum<T>::value>
struct EmJsonIntegerOf_ { using type = T; };
template<typename T>
struct EmJsonIntegerOf_<T, true> { using type = typename std::underlying_type<T>::type; };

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

    // Gets a string value (escape sequences are decoded, '\uXXXX' to UTF-8).
    // 'destMaxLen' is the 'dest' buffer size (i.e. including the null terminator).
    // NOTE: if the value is longer than the buffer it will be truncated.
    bool getString(const char* key, char* dest, size_t destMaxLen, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getString(const char* key, EmStringBase& dest, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        // Buffer size is capacity + 1 (null terminator)
        return getString(key, dest.buffer(), dest.capacity() + 1, scope);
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
    // The item is returned as it is in the JSON document (i.e. no escape sequences decoding).
    // 'destMaxLen' is the 'dest' buffer size (i.e. including the null terminator).
    bool getItemAsString(const char* key, char* dest, size_t destMaxLen, EmJsonValueType& type, const EmJsonInnerObj& scope = EmJsonInnerObj()) const;
    bool getItemAsString(const char* key, EmStringBase& dest, EmJsonValueType& type, const EmJsonInnerObj& scope = EmJsonInnerObj()) const {
        // Buffer size is capacity + 1 (null terminator)
        return getItemAsString(key, dest.buffer(), dest.capacity() + 1, type, scope);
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
                unescapeTo_(strView.data, strView.length, targetRow, stringBufferSize);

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
            // Buffer size is capacity + 1 (null terminator)
            unescapeTo_(strView.data, strView.length, strBuf.buffer(), strBuf.capacity() + 1);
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
    template<typename T, typename F>
    bool forEachRootArrayInteger(F callback) const {
        return forEachArrayInteger<T>(EmJsonInnerObj(), callback);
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
    template<typename T, typename F>
    bool forEachRootArrayFloat(F callback) const {
        return forEachArrayFloat<T>(EmJsonInnerObj(), callback);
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
    // The root scope is the document without leading and trailing white spaces.
    // An empty (or white spaces only) document returns an invalid scope.
    EmJsonInnerObj getRootScope_() const {
        if (!m_jsonStr || m_jsonLen == 0) {
            return EmJsonInnerObj();
        }
        size_t start = 0;
        size_t end = m_jsonLen - 1;
        while (start <= end && isJsonSpace_(m_jsonStr[start])) {
            ++start;
        }
        if (start > end) {
            return EmJsonInnerObj();
        }
        while (end > start && isJsonSpace_(m_jsonStr[end])) {
            --end;
        }
        return EmJsonInnerObj(start, end);
    }

    static bool isJsonSpace_(char c) {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n';
    }

    // Parses an integer (base 10) checking it fits into 'T'.
    // Returns false if there is no number or the number is out of 'T' range.
    template<typename T>
    static bool parseInteger_(const char* str, char** endPtr, T& value) {
        static_assert(std::is_integral<T>::value, "An integer type is requested for this function.");
        *endPtr = const_cast<char*>(str);
        if (std::is_unsigned<T>::value) {
            // strtoull accepts '-' (i.e. "-1" -> ULLONG_MAX)!
            if (*str == '-' || !isdigit(static_cast<unsigned char>(*str))) {
                return false;
            }
            errno = 0;
            const unsigned long long v = strtoull(str, endPtr, 10);
            if (*endPtr == str || errno == ERANGE ||
                v > static_cast<unsigned long long>(std::numeric_limits<T>::max())) {
                return false;
            }
            value = static_cast<T>(v);
            return true;
        }
        if (*str != '-' && !isdigit(static_cast<unsigned char>(*str))) {
            return false;
        }
        errno = 0;
        const long long v = strtoll(str, endPtr, 10);
        if (*endPtr == str || errno == ERANGE ||
            v < static_cast<long long>(std::numeric_limits<T>::min()) ||
            v > static_cast<long long>(std::numeric_limits<T>::max())) {
            return false;
        }
        value = static_cast<T>(v);
        return true;
    }

    static bool parseHex4_(const char* p, size_t available, uint32_t& value) {
        if (available < 4) {
            return false;
        }
        value = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = p[i];
            value <<= 4;
            if (c >= '0' && c <= '9')      value |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') value |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') value |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    static size_t encodeUtf8_(uint32_t cp, char* out) {
        if (cp < 0x80) {
            out[0] = static_cast<char>(cp);
            return 1;
        }
        if (cp < 0x800) {
            out[0] = static_cast<char>(0xC0 | (cp >> 6));
            out[1] = static_cast<char>(0x80 | (cp & 0x3F));
            return 2;
        }
        if (cp < 0x10000) {
            out[0] = static_cast<char>(0xE0 | (cp >> 12));
            out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out[2] = static_cast<char>(0x80 | (cp & 0x3F));
            return 3;
        }
        out[0] = static_cast<char>(0xF0 | (cp >> 18));
        out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out[3] = static_cast<char>(0x80 | (cp & 0x3F));
        return 4;
    }

    // Copies a JSON string content (i.e. without quotes) into 'dest' decoding the escape
    // sequences ('\uXXXX' and surrogate pairs are converted to UTF-8).
    // 'destSize' is the 'dest' buffer size (i.e. including the null terminator).
    // The result is truncated if too long (an escape sequence is never split).
    // Returns the result length.
    static size_t unescapeTo_(const char* src, size_t srcLen, char* dest, size_t destSize) {
        if (!dest || destSize == 0) {
            return 0;
        }
        const size_t maxLen = destSize - 1;
        size_t o = 0;
        for (size_t i = 0; i < srcLen && o < maxLen; ++i) {
            char c = src[i];
            if (c != '\\' || i + 1 >= srcLen) {
                dest[o++] = c;
                continue;
            }
            c = src[++i];
            switch (c) {
                case 'n': dest[o++] = '\n'; break;
                case 'r': dest[o++] = '\r'; break;
                case 't': dest[o++] = '\t'; break;
                case 'b': dest[o++] = '\b'; break;
                case 'f': dest[o++] = '\f'; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!parseHex4_(src + i + 1, srcLen - i - 1, cp)) {
                        dest[o++] = '?'; // Invalid sequence
                        break;
                    }
                    i += 4; // 'i' at the last hex digit
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        // High surrogate: must be followed by '\u' low surrogate
                        uint32_t low = 0;
                        if (i + 2 < srcLen && src[i + 1] == '\\' && src[i + 2] == 'u' &&
                            parseHex4_(src + i + 3, srcLen - i - 3, low) &&
                            low >= 0xDC00 && low <= 0xDFFF) {
                            cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                            i += 6;
                        } else {
                            cp = 0xFFFD; // Replacement char
                        }
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        cp = 0xFFFD; // Lone low surrogate
                    }
                    char utf8[4];
                    const size_t n = encodeUtf8_(cp, utf8);
                    if (o + n > maxLen) {
                        i = srcLen; // No room: stop (do not split the UTF-8 sequence)
                        break;
                    }
                    memcpy(dest + o, utf8, n);
                    o += n;
                } break;
                default: // '"', '\\', '/' and any other char are copied as they are
                    dest[o++] = c;
                    break;
            }
        }
        dest[o] = '\0';
        return o;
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
        typename EmJsonIntegerOf_<T>::type v; // Enums are parsed as their underlying type
        if (!parseInteger_(ptr, &endPtr, v)) {
            return false; // Not a number or out of range
        }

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

    static bool is2Digits_(const char* p) {
        return isdigit(static_cast<unsigned char>(p[0])) &&
               isdigit(static_cast<unsigned char>(p[1]));
    }

    static int daysInMonth_(int year, int month) {
        static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
        if (month == 2 && ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0)) {
            return 29;
        }
        return days[month - 1];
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
            typename EmJsonIntegerOf_<T>::type value; // Enums are parsed as their underlying type
            if (!parseInteger_(valuePtr, &endPtr, value)) {
                return; // Not a number or out of range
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

            outValue = static_cast<T>(value);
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
        int offsetSec = 0; // Time zone offset (i.e. local time - UTC)

        //
        // Optional time part:
        // YYYY-MM-DDTHH:MM:SS[.fff][Z|+HH:MM|-HH:MM|+HHMM|-HHMM]
        // YYYY-MM-DD HH:MM:SS[.fff][Z|+HH:MM|-HH:MM|+HHMM|-HHMM]
        // NOTE: no time zone means UTC
        //
        if (view.length > 10) {
            if (view.length < 19 || (ts[10] != 'T' && ts[10] != ' ') ||
                !is2Digits_(&ts[11]) || ts[13] != ':' ||
                !is2Digits_(&ts[14]) || ts[16] != ':' ||
                !is2Digits_(&ts[17])) {
                return; // Malformed time
            }
            hour = parse2Digits_(&ts[11]);
            minute = parse2Digits_(&ts[14]);
            second = parse2Digits_(&ts[17]);

            size_t i = 19;
            // Optional fraction of seconds (ignored)
            if (i < view.length && ts[i] == '.') {
                ++i;
                while (i < view.length && isdigit(static_cast<unsigned char>(ts[i]))) {
                    ++i;
                }
            }
            // Optional time zone
            if (i < view.length) {
                if (ts[i] == 'Z' || ts[i] == 'z') {
                    ++i;
                } else if (ts[i] == '+' || ts[i] == '-') {
                    const int sign = ts[i] == '+' ? 1 : -1;
                    ++i;
                    if (i + 2 > view.length || !is2Digits_(&ts[i])) {
                        return; // Malformed time zone
                    }
                    const int offH = parse2Digits_(&ts[i]);
                    i += 2;
                    int offM = 0;
                    if (i < view.length && ts[i] == ':') {
                        ++i;
                    }
                    if (i + 2 <= view.length && is2Digits_(&ts[i])) {
                        offM = parse2Digits_(&ts[i]);
                        i += 2;
                    }
                    if (offH > 23 || offM > 59) {
                        return; // Malformed time zone
                    }
                    offsetSec = sign * (offH * 3600 + offM * 60);
                }
            }
            if (i != view.length) {
                return; // Unexpected trailing chars
            }
        }

        if (year < 1970 ||
            month < 1 ||
            month > 12 ||
            day < 1 ||
            day > daysInMonth_(year, month) ||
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

        // NOTE: computed as 64 bit to handle the time zone offset (i.e. might be negative)
        const int64_t utcSeconds = static_cast<int64_t>(daysSinceEpoch) * 86400 +
                                   (hour * 3600) +
                                   (minute * 60) +
                                   second -
                                   offsetSec;
        if (utcSeconds < 0) {
            return;
        }
        dest.value = static_cast<T>(utcSeconds);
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
    if (!actualScope.isValid() ||
        m_jsonStr[actualScope.startIdx] != '[' ||
        m_jsonStr[actualScope.endIdx] != ']') {
        return false; // Not an array
    }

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

        // Trim trailing white spaces (e.g. "[1 , 2]")
        size_t endIdx = pos - 1;
        while (endIdx > element.startIdx && isJsonSpace_(m_jsonStr[endIdx])) {
            --endIdx;
        }
        element.endIdx = endIdx;

        if (!callback(element)) {
            return false;
        }
    }
    return true;
}

template<typename F>
inline bool EmJsonReader::forEachObjectMember(const EmJsonInnerObj& scope, F callback) const {
    if (!m_jsonStr) {
        return true;
    }
    // Default (invalid) scope means the root object, as for the getters and array iteration
    const EmJsonInnerObj objectScope = scope.isValid() ? scope : getRootScope_();
    if (!objectScope.isValid()) {
        return true; // Empty document: nothing to iterate
    }
    if (m_jsonStr[objectScope.startIdx] != '{' ||
        m_jsonStr[objectScope.endIdx] != '}') {
        return false; // Not an object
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