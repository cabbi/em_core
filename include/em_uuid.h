#ifndef __EM_UUID_H__
#define __EM_UUID_H__

#include <string.h>

#include "em_defs.h"
#include "em_string.h"

#ifdef ESP_PLATFORM
#include "esp_random.h"
#else
#include <random>
#endif

// Returns a random 32 bit number.
// On ESP32 the hardware RNG is used (i.e. true random when WiFi/BT is on, otherwise pseudo random
// seeded by hardware entropy). Elsewhere a 'std::random_device' seeded generator is used.
inline uint32_t emRandom32() {
#ifdef ESP_PLATFORM
    return esp_random();
#else
    static std::mt19937 rng{std::random_device{}()};
    return static_cast<uint32_t>(rng());
#endif
}

// Generates a random id of 'length' chars taken from 'alphabet' (default: no ambiguous chars
// like 'I', 'O', 'l'). Returns the id or "" if parameters are invalid.
inline const char* generateUuid(EmStringBase& uuid, 
                                size_t length,
                                const char* alphabet = "0123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz") {
    uuid.clear();
    if (isNullOrEmpty(alphabet) || length == 0 || length > uuid.capacity()) {
        return "";
    }
    const uint32_t alphabetLen = static_cast<uint32_t>(strlen(alphabet));
    // Largest multiple of 'alphabetLen' (i.e. avoid modulo bias)
    const uint32_t limit = UINT32_MAX - (UINT32_MAX % alphabetLen);
    for (size_t i = 0; i < length; ++i) {
        uint32_t r;
        do {
            r = emRandom32();
        } while (r >= limit);
        uuid.setAt(i, alphabet[r % alphabetLen]);
    }
    uuid.setLen(length);
    return uuid.c_str();
}

#endif // __EM_UUID_H__
