#include "em_log.h"

#ifndef EM_NO_LOG

EmLogLevel EmLog::g_Level = EmLogLevel::none;
EmLogTarget* const* EmLog::g_Targets = NULL;
EmLogTarget* EmLog::g_SingleTarget[1] = { NULL };
uint8_t EmLog::g_TargetsCount = 0;

const char* levelToStr(EmLogLevel level) {
    switch (level) {
        case EmLogLevel::none: 
            return "None"; 
        case EmLogLevel::error:
            return "Error"; 
        case EmLogLevel::warning:
            return "Warning"; 
        case EmLogLevel::info:
            return "Info"; 
        case EmLogLevel::debug:
            return "Debug"; 
        case EmLogLevel::global: 
            // Avoid looping ;)
            if (EmLog::g_Level == EmLogLevel::global) {
                return "global";
            }
            return levelToStr(EmLog::g_Level); 
    }
    return "<unknown>";
}

void EmLog::log(EmLogLevel level, const char* msg) const { 
    if (checkLevel(level)) {
        writeToTargets_(level, m_Context, msg);
    }
}

void EmLog::log(EmLogLevel level, const __FlashStringHelper* msg) const { 
    if (checkLevel(level)) {
        writeToTargets_(level, m_Context, msg);
    }
}

#ifdef EM_MULTITHREAD
#include <mutex>
// Serializes the writes to the targets so log lines of different tasks do not interleave
// (e.g. a target printing level, context and message with multiple calls).
// NOTE: recursive since a target might log by itself.
static std::recursive_mutex g_logWriteMutex;
#define EM_LOG_WRITE_LOCK std::lock_guard<std::recursive_mutex> logLock(g_logWriteMutex)
#else
#define EM_LOG_WRITE_LOCK
#endif

void writeToTargets_(EmLogLevel level, const char* context, const char* msg) { 
    EM_LOG_WRITE_LOCK;
    for(uint8_t i=0; i<EmLog::getTargetsCount(); i++) {
        EmLogTarget* target = EmLog::getTargets()[i];
        if (target != nullptr) {
            target->write(level, context, msg);
        }
    }
}

void writeToTargets_(EmLogLevel level, 
                     const char* context, 
                     const __FlashStringHelper* msg) { 
    EM_LOG_WRITE_LOCK;
    for(uint8_t i=0; i<EmLog::getTargetsCount(); i++) {
        EmLogTarget* target = EmLog::getTargets()[i];
        if (target != nullptr) {
            target->write(level, context, msg);
        }
    }
}

#endif