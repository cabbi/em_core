#include "em_log.h"
#include "em_json_reader.h"

bool EmJsonReader::findMatchingScope_(const char* startPtr,
                                      char openChar,
                                      char closeChar,
                                      EmJsonInnerObj& outScope) const
{
    if (!startPtr || *startPtr != openChar) {
        return false;
    }

    outScope.startIdx = startPtr - m_jsonStr;

    int nesting = 0;
    bool inString = false;
    bool escaped = false;

    for (size_t i = outScope.startIdx; i < m_jsonLen; ++i) {
        const char c = m_jsonStr[i];
        if (inString) {
            if (escaped) {
                escaped = false;
            }
            else if (c == '\\') {
                escaped = true;
            }
            else if (c == '"') {
                inString = false;
            }
            continue;
        }

        if (c == '"') {
            inString = true;
            continue;
        }

        if (c == openChar) {
            ++nesting;
        }
        else if (c == closeChar) {
            --nesting;
            if (nesting == 0) {
                outScope.endIdx = i;
                return true;
            }
        }
    }
    return false;
}

bool EmJsonReader::getString(const char* key,
                             char* dest,
                             size_t destMaxLen,
                             const EmJsonInnerObj& scope) const {
    if (!dest || destMaxLen == 0) {
        return false;
    }

    bool success = false;
    findObjectMember(key, scope, [&](const char* valuePtr) {
        if (*valuePtr != '"') {
            return;
        }
        EmJsonStringView view;
        if (!extractStringView_(valuePtr, view)) {
            return;
        }

        const size_t copyLen = (view.length < (destMaxLen - 1))
                                ? view.length
                                : (destMaxLen - 1);

        memcpy(dest, view.data, copyLen);
        dest[copyLen] = '\0';
        success = true;
    });
    return success;
}

bool EmJsonReader::getInt(const char* key, int32_t& outValue, const EmJsonInnerObj& scope) const {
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

            outValue =static_cast<int32_t>(value);
            success = true;
        });

    return success;
}

bool EmJsonReader::getFloat(const char* key, float& outValue, const EmJsonInnerObj& scope) const {
    bool success = false;
    findObjectMember(key, scope, [&](const char* valuePtr) {
        char* endPtr = nullptr;
        float value = strtof(valuePtr, &endPtr);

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

        outValue = value;
        success = true;
    });

    return success;
}


bool EmJsonReader::getDouble(const char* key, double& outValue, const EmJsonInnerObj& scope) const {
    bool success = false;
    findObjectMember(key, scope, [&](const char* valuePtr) {
        char* endPtr = nullptr;
        double value = strtod(valuePtr, &endPtr);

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

        outValue = value;
        success = true;
    });

    return success;
}

bool EmJsonReader::getBool(const char* key, bool& outValue, const EmJsonInnerObj& scope) const {
    bool success = false;
    findObjectMember(key, scope, [&](const char* valuePtr) {
        if (strncmp(valuePtr, "true", 4) == 0 &&
            isJsonDelimiter_(valuePtr[4])) {
            outValue = true;
            success = true;
            return;
        }

        if (strncmp(valuePtr, "false", 5) == 0 &&
            isJsonDelimiter_(valuePtr[5])) {
            outValue = false;
            success = true;
            return;
        }
    });
    return success;
}

bool EmJsonReader::getTagValue(const char* key, EmTagValue& dest, const EmJsonInnerObj& scope) const {
    bool res = true;
    EmJsonValueType valueType = getValueType(key, scope);
    switch (valueType){
        case EmJsonValueType::Integer: {
                int32_t value;
                getInt(key, value, scope);
                logDebug<100>("Json", "getTagValue(%s, %d) [INT]",key, value);                 
                res = dest.setValue(static_cast<EmIntType>(value), true);                
            } break;
        case EmJsonValueType::Real: {
                float value;
                getFloat(key, value, scope);
                logDebug<100>("Json", "getTagValue(%s, %g) [FLOAT]",key, value);                 
                res = dest.setValue(value, true);
            } break;
        case EmJsonValueType::Bool: {
                bool value;
                getBool(key, value, scope);
                logDebug<100>("Json", "getTagValue(%s, %s) [BOOL]",key, value?"TRUE":"FALSE");                 
                res = dest.setValue(value, true);
            } break;
        case EmJsonValueType::Timestamp: {
                EmEpoch value;
                getEpoch(key, value, scope);
                res = dest.setEpoch(value, true);
            } break;
        default:
            res = false;
            break;
    }
    return res;
}

EmJsonValueType EmJsonReader::getValueType(const char* key, const EmJsonInnerObj& scope) const {
    EmJsonValueType result = EmJsonValueType::Undefined;
    findObjectMember(key, scope, [&](const char* valptr) {
            const char firstChar = *valptr;
            // String / Timestamp
            if (firstChar == '"') {
                EmJsonStringView view;
                if (extractStringView_(valptr, view) &&
                    isTimestampString_(view)) {
                    result = EmJsonValueType::Timestamp;
                } else {
                    result = EmJsonValueType::String;
                }
                return;
            }

            // Object
            if (firstChar == '{') {
                result = EmJsonValueType::Object;
                return;
            }

            // Array
            if (firstChar == '[') {
                result = EmJsonValueType::Array;
                return;
            }

            // Null
            if (strncmp(valptr, "null", 4) == 0)
            {
                result = EmJsonValueType::Null;
                return;
            }

            // Bool
            if (strncmp(valptr, "true", 4) == 0 ||
                strncmp(valptr, "false", 5) == 0) {
                result = EmJsonValueType::Bool;
                return;
            }

            // Number
            if (firstChar == '-' ||
                (firstChar >= '0' &&
                 firstChar <= '9'))
            {
                const char* p = valptr;

                while (*p &&
                       *p != ',' &&
                       *p != '}' &&
                       *p != ']' &&
                       *p != ' ' &&
                       *p != '\r' &&
                       *p != '\n') {
                    if (*p == '.' ||
                        *p == 'e' ||
                        *p == 'E') {
                        result = EmJsonValueType::Real;
                        return;
                    }
                    ++p;
                }
                result = EmJsonValueType::Integer;
                return;
            }
        });

    return result;
}

bool EmJsonReader::getNestedObject(const char* parentKey,
                                   EmJsonInnerObj& outDict,
                                   const EmJsonInnerObj& parentScope) const {
    bool success = false;
    findObjectMember(parentKey, parentScope, [&](const char* valuePtr) {
        success = findMatchingScope_(valuePtr, '{', '}', outDict);
    });

    return success;
}

bool EmJsonReader::getNestedArray(const char* parentKey, 
                                  EmJsonInnerObj& outArray, 
                                  const EmJsonInnerObj& parentScope) const {
    bool success = false;
    findObjectMember(parentKey, parentScope, [&](const char* valuePtr) {
        success = findMatchingScope_(valuePtr, '[', ']', outArray);
    });

    return success;
}
