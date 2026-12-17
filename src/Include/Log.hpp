#pragma once

#include "Types.hpp"

namespace Log
{
    enum class Level : Types::U8
    {
        Error = 0,
        Warn,
        Info,
        Debug,
        Trace
    };

    enum class Category : Types::U16
    {
        General = 0,
        Cpu,
        Decoder,
        Mmu,
        Memory,
        Mmio,
        Irq,
        Gic,
        Timer,
        Smc,
        Device,
        Diff,
        Machine,
        Count
    };

    struct Config
    {
        Level maxLevel;
        Types::U32 enabledCategories;
        const char* filePath;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();

    bool IsEnabled(Category category, Level level);
    void Emit(Category category, Level level, const char* format, ...);
    void Flush();
}

#define LOG_AT(category, level, ...) \
    do { \
        if (Log::IsEnabled(category, level)) Log::Emit(category, level, __VA_ARGS__); \
    } while (0)

#define LOG_ERROR(category, ...) LOG_AT(category, Log::Level::Error, __VA_ARGS__)
#define LOG_WARN(category, ...)  LOG_AT(category, Log::Level::Warn, __VA_ARGS__)
#define LOG_INFO(category, ...)  LOG_AT(category, Log::Level::Info, __VA_ARGS__)
#define LOG_DEBUG(category, ...) LOG_AT(category, Log::Level::Debug, __VA_ARGS__)
#define LOG_TRACE(category, ...) LOG_AT(category, Log::Level::Trace, __VA_ARGS__)
