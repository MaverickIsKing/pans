#ifndef PANS_INCLUDE_PANS_LOGGER_LOG_LEVEL_H
#define PANS_INCLUDE_PANS_LOGGER_LOG_LEVEL_H

#include <cstdint>
#include <string_view>

#include <pans/export.h>

namespace pans {

class PANS_API LogLevel final {
public:
    enum class Level : std::uint8_t {
        LOG_LV_DEBUG = 1, // Record debug details, eg: variable values, program exectuion streamline, etc.
        LOG_LV_INFO = 2, // Record runtime info, eg: service started, DB connected, players connected, etc.
        LOG_LV_WARN = 3, // Possible errors or functional abnormalities, but the program is still running.
        LOG_LV_ERROR = 4, // Operational failures or functional abnormalities/errors, need immediate inspection and disposal.
        LOG_LV_FATAL = 5, // Sever malfunction. Continue running the program will result in major catastrophes.
        LOG_LV_OFF = 6, // Turn off logger.
    };

    [[nodiscard]] static std::string_view ToString(Level level) noexcept;
    [[nodiscard]] static LogLevel::Level FromString(std::string_view value) noexcept;
};

}


#endif