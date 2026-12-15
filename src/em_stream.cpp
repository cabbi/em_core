#include "em_stream.h"
#include <cstdarg>
#include <cstdio>
#include <new>

size_t EmPrint::printf(const char *format, ...) {
    if (format == nullptr) {
        return 0;
    }

    // Set up a local stack buffer for the formatted string
    char buffer[256]; 

    // Initialize the variable argument list
    va_list args;
    va_start(args, format);
    va_list argsCopy;
    va_copy(argsCopy, args);

    // Format the string safely. vsnprintf returns the total characters needed.
    int len = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    size_t written = 0;
    if (len < 0) {
        // Formatting failed
    } else if (static_cast<size_t>(len) < sizeof(buffer)) {
        written = write(buffer, len);
    } else {
        // Longer than the stack buffer: format again into a heap buffer
        // (falls back to the truncated text if out of memory).
        char* heapBuf = new (std::nothrow) char[len + 1];
        if (heapBuf != nullptr) {
            vsnprintf(heapBuf, len + 1, format, argsCopy);
            written = write(heapBuf, len);
            delete[] heapBuf;
        } else {
            written = write(buffer, static_cast<int>(sizeof(buffer) - 1));
        }
    }
    va_end(argsCopy);
    return written;
}
