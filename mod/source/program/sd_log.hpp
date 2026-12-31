#pragma once

#include <common.hpp>
#include <string_view>
#include <lib/log/ilogger.hpp>

namespace mk8p::sdlog {
    constexpr const char* Dir      = "sd:/mk8dx-8p";
    constexpr const char* LogPath  = "sd:/mk8dx-8p/log.txt";
    constexpr const char* PrevPath = "sd:/mk8dx-8p/log.prev.txt";

    /* Mounts the SD card and opens the log (keeping one previous log). Safe to call once fs works. */
    bool Open();
    bool IsOpen();
    /* From here on a thread of its own writes the lines (the loggers no longer wait for the SD card). */
    void GoAsync();
    void Watch();   /* every frame: the writer stopped once in the emulator (0.13.0-beta.10's tests): then the loggers write again */
    void Flush();   /* before the process ends by an abort */
    /* Milliseconds since boot, for log stamps. */
    u64 NowMs();
}

/* Lines logged before Open() are kept in memory and written out on Open(). Each line is flushed. */
struct SdLogger : public exl::log::ILogger {
    virtual void LogRaw(std::string_view string) final;
};

#define LOG(fmt, ...) do { \
    u64 _ms = ::mk8p::sdlog::NowMs(); \
    Logging.Log("[%5lu.%03lu] " fmt "\n", _ms / 1000, _ms % 1000, ##__VA_ARGS__); \
} while (0)
