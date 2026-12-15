#include "em_json_reader.h"

bool EmJsonReader::findMatchingScope_(const char* startPtr,
                                      char openChar,
                                      char closeChar,
                                      EmJsonInnerObj& outScope) const
{
    if (!m_jsonStr || !startPtr || *startPtr != openChar) {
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
    if (!m_jsonStr || !dest || destMaxLen == 0) {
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

        // Copy decoding escape sequences (truncated if too long)
        unescapeTo_(view.data, view.length, dest, destMaxLen);
        success = true;
    });
    return success;
}

bool EmJsonReader::getItemAsString(const char* key, char* dest, size_t destMaxLen, EmJsonValueType& type, const EmJsonInnerObj& scope) const {
    if (!dest || destMaxLen == 0) {
        return false;
    }

    EmJsonStringView view;
    type = getValueType(key, view, scope);
    // NOTE: 'destMaxLen' includes the null terminator
    if (type == EmJsonValueType::Undefined ||
        view.data == nullptr ||
        view.length >= destMaxLen) {
        return false;
    }
    memcpy(dest, view.data, view.length);
    dest[view.length] = '\0';
    return true;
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
                EmIntType value;
                EmUIntType uValue;
                if (getInt(key, value, scope)) {
                    res = dest.setValue(value, true);
                } else if (getInt(key, uValue, scope)) {
                    // Too big for a signed integer, fits unsigned
                    res = dest.setValue(uValue, true);
                } else {
                    res = false; // Out of range
                }
            } break;
        case EmJsonValueType::Real: {
                float value;
                if (getFloat(key, value, scope)) {
                    res = dest.setValue(value, true);
                } else {
                    res = false;
                }                
            } break;
        case EmJsonValueType::Bool: {
                bool value;
                if (getBool(key, value, scope)) {
                    res = dest.setValue(value, true);
                } else {
                    res = false;
                }                
            } break;
        case EmJsonValueType::Timestamp: {
                EmEpoch value;
                if (getEpoch(key, value, scope)) {
                    res = dest.setEpoch(value, true);
                } else {
                    res = false;
                }                
            } break;
        default:
            res = false;
            break;
    }
    return res;
}

EmJsonValueType EmJsonReader::getValueType_(const char* key, EmJsonStringView* strView, const EmJsonInnerObj& scope) const {
    EmJsonValueType result = EmJsonValueType::Undefined;
    findObjectMember(key, scope, [&](const char* valptr) {
            const char firstChar = *valptr;
            // String / Timestamp
            if (firstChar == '"') {
                EmJsonStringView view;
                if (extractStringView_(valptr, view) &&
                    isTimestampString_(view)) {
                    if (strView != nullptr) {
                        *strView = view;
                    }
                    result = EmJsonValueType::Timestamp;
                } else {
                    if (strView != nullptr) {
                        *strView = view;
                    }
                    result = EmJsonValueType::String;
                }
                return;
            }

            // Object
            if (firstChar == '{') {
                result = EmJsonValueType::Object;
                if (strView != nullptr) {
                    EmJsonInnerObj objScope;
                    if (findMatchingScope_(valptr, '{', '}', objScope)) {
                        strView->data = valptr;
                        strView->length = objScope.endIdx-objScope.startIdx+1;
                    }
                }
                return;
            }

            // Array
            if (firstChar == '[') {
                result = EmJsonValueType::Array;
                if (strView != nullptr) {
                    EmJsonInnerObj objScope;
                    if (findMatchingScope_(valptr, '[', ']', objScope)) {
                        strView->data = valptr;
                        strView->length = objScope.endIdx-objScope.startIdx+1;
                    }
                }
                return;
            }

            // Null
            if (strncmp(valptr, "null", 4) == 0)
            {
                result = EmJsonValueType::Null;
                if (strView != nullptr) {
                    strView->data = valptr;
                    strView->length = 4;
                }
                return;
            }

            // Bool
            if (strncmp(valptr, "true", 4) == 0 ||
                strncmp(valptr, "false", 5) == 0) {
                result = EmJsonValueType::Bool;
                if (strView != nullptr) {
                    strView->data = valptr;
                    strView->length = valptr[0]=='t' ? 4 : 5;
                }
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
                        if (strView != nullptr) {
                            while (*p &&
                                   *p != ',' &&
                                   *p != '}' &&
                                   *p != ']' &&
                                   *p != ' ' &&
                                   *p != '\r' &&
                                   *p != '\n') ++p;
                            strView->data = valptr;
                            strView->length = p - valptr;
                        }
                        return;
                    }
                    ++p;
                }
                result = EmJsonValueType::Integer;
                if (strView != nullptr) {
                    strView->data = valptr;
                    strView->length = p - valptr;
                }
                return;
            }
        });

    return result;
}

bool EmJsonReader::getNestedObject(const char* parentKey,
                                   EmJsonInnerObj& outObject,
                                   const EmJsonInnerObj& parentScope) const {
    bool success = false;
    findObjectMember(parentKey, parentScope, [&](const char* valuePtr) {
        success = findMatchingScope_(valuePtr, '{', '}', outObject);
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
