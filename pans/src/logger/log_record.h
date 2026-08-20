#ifndef PANS_SRC_LOGGER_LOG_RECORD_H
#define PANS_SRC_LOGGER_LOG_RECORD_H

#include <chrono>
#include <cstdint>
// #include <source_location>
#include <string_view>

#include <pans/logger/log_level.h>
#include <pans/macros.h>

namespace pans::detail {

struct LogRecordView {
    LogLevel::Level m_level = LogLevel::Level::LOG_LV_DEBUG;
    std::string_view m_loggerName = ""; // name for the logger (can have many loggers)
    std::string_view m_message = ""; // log record content
    std::chrono::system_clock::time_point m_timestamp; 
    std::chrono::steady_clock::duration m_elapsed;
    u64 m_threadID = 0; // thread Id
    u64 m_fiberID = 0; // coroutine Id
    std::string_view m_threadName = "";
    std::string_view m_fileName = "";
    u32 m_line = 0; // line #
    // std::string_view m_functionName = "";
    // std::source_location m_location; // C++20 standard, represents file location, done by the compiler, 0 runtime costs (absolute path, redundant!!)
};


} 


#endif