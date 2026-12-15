#ifndef __EM_JSON_WRITER_H
#define __EM_JSON_WRITER_H

#include <cmath>
#include <type_traits>

#include "em_string.h"
#include "em_tag.h"

using LevelSequenceType = uint32_t;
constexpr uint8_t MaxNestedLevels = sizeof(LevelSequenceType)*8;

enum class EmJsonStructureType: int8_t {
    None = -1,
    Object = 0,
    Array = 1
};

// A tiny sequencial JSON writer that can append elements to a string buffer.
// This class allows sequential JSON compilation without using(allocating any heap memory.
//
// Example usage:
// -------------.
//     EmStringL jsonBuffer;
//     EmJsonWriter writer(jsonBuffer);
//     writer.beginObject();
//     writer.addString("key1", "value1");
//     writer.addInt("key2", 42);
//     writer.beginObject("nested_dict");
//     writer.addBool("is_valid", true);
//     writer.addRealArray("my_numbers", 1.2, 2.3, 3.4, 4.5);
//     writer.finalize(); // Close the nested objects
//
// Guarantees:
//  - Keys and string values are escaped (i.e. '"', '\', control chars) so the output is valid JSON.
//  - NaN and infinite real values are written as 'null' (JSON has no NaN/Inf).
//  - Each element is written entirely or not at all (i.e. no truncated elements).
//  - Room for closing all the open objects/arrays is always kept, so 'finalize' always
//    produces a well formed document, even when the target string is full.
//  - Any element that could not be written (i.e. no space left or wrong call sequence) sets
//    a sticky error flag: check 'hasError()' before sending the document.
//
class EmJsonWriter {
public:
    // Bind to your custom string reference
    EmJsonWriter(EmStringBase& target) : m_target(target) {}

    ~EmJsonWriter() {
        finalize();
    }

    // Closes any left nested structure of the JSON composition.
    void finalize() {
        while (end());
    }

    // Closes the last nested structure of the JSON composition if any.
    bool end() {
        bool any = false;
        switch (currentStructureType()) {
            case EmJsonStructureType::Object:
                if (m_target.append("}") != EmStrResult::success) {
                    m_hasError = true; // Should never happen since room for closers is reserved
                }
                any = true;
                break;
            case EmJsonStructureType::Array:
                if (m_target.append("]") != EmStrResult::success) {
                    m_hasError = true; // Should never happen since room for closers is reserved
                }
                any = true;
                break;
            default:
                break;
        }
        if (any) {
            m_nestedLevelTypes &= ~((LevelSequenceType)1 << (m_level - 1));
            --m_level;
            if (m_level == 0) {
                m_rootValueWritten = true;
            }
        }
        return any;
    }

    // Returns true if any element could not be written (e.g. not enough space in the
    // target string or element added in the wrong context). The document is still well
    // formed once finalized, but it misses the failed elements.
    bool hasError() const {
        return m_hasError;
    }

    // Resets the error flag.
    void clearError() {
        m_hasError = false;
    }

    // Returns the current  JSON nested level
    uint8_t getNestedLevel() {
        return m_level;
    }

    // Checks if the JSON has any free nested levels
    bool hasFreeNestedLevels() {
        return getNestedLevel() < MaxNestedLevels;
    }

    // Returns the current level structure type
    EmJsonStructureType currentStructureType() {
        if (m_level == 0) {
            return EmJsonStructureType::None;
        }
        return (m_nestedLevelTypes & (1U<<(m_level-1))) == 0 ?
               EmJsonStructureType::Object :
               EmJsonStructureType::Array;
    }

    // Opens a nested object. This object has no key, so it can be at level 0 or within an array.
    bool beginObject() {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return beginStructure_(nullptr, EmJsonStructureType::Object);
    }

    // Opens a nested object to an object. 'key' must not be null or empty.
    bool beginObject(const char* key) {
        if (currentStructureType() != EmJsonStructureType::Object ||
            isNullOrEmpty(key)) {
            return fail_();
        }
        return beginStructure_(key, EmJsonStructureType::Object);
    }

    // Adds an object content to an object.
    // This method is used in case you already have a well formatted element, object or array string.
    // NOTE: 'content' is written as is (i.e. no escaping), it MUST be valid JSON!
    bool addObject(const char* key, const char* content) {
        if (documentComplete_() ||
            !hasFreeNestedLevels() ||
            isNullOrEmpty(key) ||
            isNullOrEmpty(content) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append(content) == EmStrResult::success;
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    // Begins an array from level 0 or a nested array.
    bool beginArray() {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return beginStructure_(nullptr, EmJsonStructureType::Array);
    }

    // Opens a nested array to an object. 'key' must not be null or empty.
    bool beginArray(const char* key) {
        if (currentStructureType() != EmJsonStructureType::Object ||
            isNullOrEmpty(key)) {
            return fail_();
        }
        return beginStructure_(key, EmJsonStructureType::Array);
    }

    // Append a string value to an object
    bool addString(const char* key, const char* value) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addString_(key, value);
    }

    // Append a string value to an object
    bool addString(const char* key, const EmStringBase& value) {
        return addString(key, value.c_str());
    }

    // Append a string value to an array or as root value
    bool addString(const char* value) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addString_(nullptr, value);
    }

    // Append a string value to an array or as root value
    bool addString(const EmStringBase& value) {
        return addString(value.c_str());
    }

    // Append an integer value to an object
    template<typename T>
    bool addInt(const char* key, T value) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addInt_(key, value);
    }

    // Append an integer value to an array or as root value
    template<typename T>
    bool addInt(T value) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addInt_(nullptr, value);
    }

    // Append a real value to an object
    template<typename T>
    bool addReal(const char* key, T value) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addReal_(key, value);
    }

    // Append a real value to an array or as root value
    template<typename T>
    bool addReal(T value) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addReal_(nullptr, value);
    }

    // Append a boolean value to an object
    bool addBool(const char* key, bool value) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addBool_(key, value);
    }

    // Append a boolean value to an array or as root value
    bool addBool(bool value) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addBool_(nullptr, value);
    }

    // Append a timestamp value to an object
    template<typename T>
    bool addTimestamp(const char* key, const EmEpochBase<T>& timestamp) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addTimestamp_(key, timestamp);
    }

    // Append a timestamp value to an array or as root value
    template<typename T>
    bool addTimestamp(const EmEpochBase<T>& timestamp) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addTimestamp_(nullptr, timestamp);
    }

    // Append a null value to an object
    bool addNull(const char* key) {
        if (isNullOrEmpty(key)||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addNull_(key);
    }
    // Append a null value to an array or as root value
    bool addNull() {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addNull_(nullptr);
    }

#ifdef EM_STD_LIB // EmTagValue needs the standard library
    // Append a tag value to an object
    bool addTag(const char* key, const EmTagValue& value) {
        switch (value.getType()) {
            case EmTagValueType::vt_bool:
                return addBool(key, value.asBool());
            case EmTagValueType::vt_int:
                return addInt(key, value.asInt());
            case EmTagValueType::vt_uint:
                return addInt(key, value.asUInt());
            case EmTagValueType::vt_real:
                return addReal(key, value.asReal());
            //case EmTagValueType::vt_string:
            //    return addString(key, value.asString());
            case EmTagValueType::vt_epoch:
                return addTimestamp(key, value.asEpoch());
            case EmTagValueType::vt_undefined:
                return addNull(key);
        }
        return fail_();
    }

    // Append a tag value to an array or as root value
    bool addTag(const EmTagValue& value) {
        switch (value.getType()) {
            case EmTagValueType::vt_bool:
                return addBool(value.asBool());
            case EmTagValueType::vt_int:
                return addInt(value.asInt());
            case EmTagValueType::vt_uint:
                return addInt(value.asUInt());
            case EmTagValueType::vt_real:
                return addReal(value.asReal());
            //case EmTagValueType::vt_string:
            //    return addString(key, value.asString());
            case EmTagValueType::vt_epoch:
                return addTimestamp(value.asEpoch());
            case EmTagValueType::vt_undefined:
                return addNull();
        }
        return fail_();
    }
#endif // EM_STD_LIB

    // Append integer values to an array within an object
    template<typename... Args>
    bool addIntArray(const char* key, Args... args) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(key, args...);
    }

    // Append integer values to an array within an array or as root value
    template<typename... Args>
    bool addIntArray(Args... args) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(nullptr, args...);
    }

    // Append real values to an array within an object
    template<typename... Args>
    bool addRealArray(const char* key, Args... args) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(key, args...);
    }

    // Append real values to an array within an array or as root value
    template<typename... Args>
    bool addRealArray(Args... args) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(nullptr, args...);
    }

    // Append boolean values to an array within an object
    template<typename... Args>
    bool addBoolArray(const char* key, Args... args) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(key, args...);
    }

    // Append boolean values to an array within an array or as root value
    template<typename... Args>
    bool addBoolArray(Args... args) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(nullptr, args...);
    }

    template<typename... Args>
    bool addStringArray(bool discardNullsOrEmpty, const char* key, Args... args) {
        bool hasElements = false;
        if (documentComplete_() ||
            !hasFreeNestedLevels() ||
            isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append("[") == EmStrResult::success &&
                        appendStrArrayItems_(hasElements, discardNullsOrEmpty, args...) &&
                        m_target.append("]") == EmStrResult::success;
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    // Append any mixed primitive values (i.e. string, bool, number and null) to an array within an object
    template<typename... Args>
    bool addPrimitiveArray(const char* key, Args... args) {
        if (isNullOrEmpty(key) ||
            currentStructureType() != EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(key, args...);
    }

    // Append any mixed primitive values (i.e. string, bool, number and null) to an array within an array or as root value
    template<typename... Args>
    bool addPrimitiveArray(Args... args) {
        if (currentStructureType() == EmJsonStructureType::Object) {
            return fail_();
        }
        return addPrimitiveArray_(nullptr, args...);
    }


protected:
    // Sets the error flag and returns false
    bool fail_() {
        m_hasError = true;
        return false;
    }

    // Completes an element write.
    // If the write failed, or if there is no more room to close the open structures
    // (plus 'newStructures' about to be opened), the target string is restored to
    // 'startLen' and the error flag is set.
    bool commitElement_(size_t startLen, bool ok, uint8_t newStructures = 0) {
        if (ok && m_target.spaceLeft() >= static_cast<size_t>(m_level) + newStructures) {
            return true;
        }
        m_target.setLen(startLen);
        return fail_();
    }

    bool beginStructure_(const char* key, EmJsonStructureType structType) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append(structType == EmJsonStructureType::Object ? "{" : "[") == EmStrResult::success;
        if (!commitElement_(len, ok, 1)) {
            return false;
        }
        markElementWritten_(false);
        beginNewStructure_(structType);
        return true;
    }

    void beginNewStructure_(EmJsonStructureType structType) {
        ++m_level;
        const LevelSequenceType mask = (LevelSequenceType)1 << (m_level - 1);
        if (structType == EmJsonStructureType::Array) {
            m_nestedLevelTypes |= mask;
        } else {
            m_nestedLevelTypes &= ~mask;
        }
        resetElementWritten_(); // Reset for the new nested object
    }

    // Appends 'str' as a quoted and escaped JSON string (RFC 8259).
    // Non ASCII chars (i.e. UTF-8 sequences) are copied as they are.
    bool appendQuoted_(const char* str) {
        if (m_target.append("\"") != EmStrResult::success) {
            return false;
        }
        const char* p = str ? str : "";
        const char* run = p; // Begin of the chars to be copied as they are
        for (; *p; ++p) {
            const unsigned char c = static_cast<unsigned char>(*p);
            const char* esc = nullptr;
            char uBuf[7];
            switch (c) {
                case '"':  esc = "\\\""; break;
                case '\\': esc = "\\\\"; break;
                case '\n': esc = "\\n";  break;
                case '\r': esc = "\\r";  break;
                case '\t': esc = "\\t";  break;
                case '\b': esc = "\\b";  break;
                case '\f': esc = "\\f";  break;
                default:
                    if (c < 0x20) {
                        snprintf(uBuf, sizeof(uBuf), "\\u%04x", c);
                        esc = uBuf;
                    }
                    break;
            }
            if (esc) {
                if (m_target.append(run, static_cast<size_t>(p - run), false) != EmStrResult::success ||
                    m_target.append(esc) != EmStrResult::success) {
                    return false;
                }
                run = p + 1;
            }
        }
        return m_target.append(run, static_cast<size_t>(p - run), false) == EmStrResult::success &&
               m_target.append("\"") == EmStrResult::success;
    }

    // Appends the element separator (if needed) and the quoted key followed by ':' (if any)
    bool appendPrefixAndKey_(const char* key) {
        if (m_target.append(prefix_()) != EmStrResult::success) {
            return false;
        }
        if (isNullOrEmpty(key)) {
            return true;
        }
        return appendQuoted_(key) &&
               m_target.append(":") == EmStrResult::success;
    }

    template<typename... Args>
    bool addPrimitiveArray_(const char* key, Args... args) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append("[") == EmStrResult::success &&
                        appendArrayItems_(args...) &&
                        m_target.append("]") == EmStrResult::success;
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    bool addString_(const char* key, const char* value) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        appendQuoted_(value);
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    template<typename T>
    bool addInt_(const char* key, T value) {
        static_assert(std::is_integral<T>::value, "An integer type is requested for this function.");

        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        appendIntValue_(value);
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    template<typename T>
    bool addReal_(const char* key, T value) {
        static_assert(std::is_floating_point<T>::value, "A floating point type is requested for this function.");

        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        bool ok = appendPrefixAndKey_(key);
        if (ok) {
            if (!std::isfinite(value)) {
                // JSON has no NaN/Inf
                ok = m_target.append("null") == EmStrResult::success;
            } else {
                // Max significant digits: float 7, double 15 (i.e. no noise digits)
                const int digits = std::is_same<T, float>::value ? 7 : 15;
                ok = m_target.appendFormat(false, "%.*g", digits, static_cast<double>(value)) == EmStrResult::success;
            }
        }
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    bool addBool_(const char* key, bool value) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append(value ? "true" : "false") == EmStrResult::success;
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    template<typename T>
    bool addTimestamp_(const char* key, const EmEpochBase<T>& timestamp) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        EmStringS dt;
        if (!dt.toTimestamp(timestamp)) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        appendQuoted_(dt.c_str());
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    bool addNull_(const char* key) {
        if (documentComplete_() ||
            !hasFreeNestedLevels()) {
            return fail_();
        }
        const size_t len = m_target.length();
        const bool ok = appendPrefixAndKey_(key) &&
                        m_target.append("null") == EmStrResult::success;
        if (!commitElement_(len, ok)) {
            return false;
        }
        markElementWritten_();
        return true;
    }

    template<typename T>
    bool appendIntValue_(T value) {
        if (std::is_signed<T>::value) {
            return m_target.appendFormat(false, "%jd", static_cast<intmax_t>(value)) == EmStrResult::success;
        }
        return m_target.appendFormat(false, "%ju", static_cast<uintmax_t>(value)) == EmStrResult::success;
    }

    // Base case: exactly one item remaining (no trailing comma needed)
    template<typename T> typename std::enable_if<std::is_integral<T>::value && !std::is_same<T, bool>::value, bool>::type
    appendArrayItem_(T item) {
        return appendIntValue_(item);
    }
    bool appendArrayItem_(double item)   {
        if (!std::isfinite(item)) {
            // JSON has no NaN/Inf
            return m_target.append("null") == EmStrResult::success;
        }
        return m_target.appendFormat(false, "%.4f", item) == EmStrResult::success;
    }
    bool appendArrayItem_(bool item)     {
        return m_target.append(item ? "true" : "false") == EmStrResult::success;
    }
    bool appendArrayItem_(const char* item)  {
        return appendQuoted_(item);
    }
    bool appendArrayItem_(std::nullptr_t) {
        return m_target.append("null") == EmStrResult::success;
    }
    bool appendArrayItems_() { return true; } // Fallback base case for completely empty arrays e.g. addIntArray("empty")

    // Single item left base case
    template<typename T>
    bool appendArrayItems_(T head) {
        return appendArrayItem_(head);
    }

    // Multiple items remaining: print head, add comma separator, recurse tail
    template<typename T, typename... Args>
    bool appendArrayItems_(T head, Args... tail) {
        return appendArrayItem_(head) &&
               m_target.append(",") == EmStrResult::success &&
               appendArrayItems_(tail...); // Tail recursion unrolling
    }

    // Fallback base case for completely empty string arrays e.g. addStrArray("empty")
    bool appendStrArrayItems_(bool& /*hasElements*/, bool /*discardNullsOrEmpty*/) {
        return true;
    }

    // Single item left base case
    bool appendStrArrayItems_(bool& hasElements, bool discardNullsOrEmpty, const char* item) {
        if (discardIfNullOrEmpty_(discardNullsOrEmpty, item)) {
            if (hasElements && m_target.append(",") != EmStrResult::success) {
                return false;
            }
            if (!appendQuoted_(item)) {
                return false;
            }
            hasElements = true;
        }
        return true;
    }

    // Multiple items remaining: print head, add comma separator, recurse tail
    template<typename... Args>
    bool appendStrArrayItems_(bool& hasElements, bool discardNullsOrEmpty, const char* head, Args... tail) {
        return appendStrArrayItems_(hasElements, discardNullsOrEmpty, head) &&
               appendStrArrayItems_(hasElements, discardNullsOrEmpty, tail...);
    }

    // Helper to discard null or empty strings if requested
    bool discardIfNullOrEmpty_(bool discardNullsOrEmpty, const char* item) {
        if (!discardNullsOrEmpty) {
            return true;
        }
        return item != nullptr && item[0] != '\0';
    }

    // Helper to handle commas between key-value pairs automatically
    const char* prefix_() {
        // NOTE: we do not mark this element since the json string append might fail!
        return isFirstElement_() ? "" : ",";
    }

    bool isFirstElement_() const {
        if (m_level == 0) {
            return true;
        }
        return (m_firstElementMask & ((LevelSequenceType)1 << (m_level - 1))) != 0;
    }

    void markElementWritten_(bool completeRootValue =true) {
        if (m_level == 0) {
            m_rootValueWritten = completeRootValue;
            return;
        }
        m_firstElementMask &= ~((LevelSequenceType)1 << (m_level - 1));
    }

    void resetElementWritten_() {
        if (m_level == 0) {
            return;
        }
        m_firstElementMask |= ((LevelSequenceType)1 << (m_level - 1));
    }

    bool documentComplete_() const {
        return m_rootValueWritten;
    }

    EmStringBase& m_target;
    uint8_t m_level = 0;
    bool m_rootValueWritten = false;
    bool m_hasError = false;
    uint32_t m_firstElementMask = 0;
    LevelSequenceType m_nestedLevelTypes = 0;
};

#endif // __EM_JSON_WRITER_H
