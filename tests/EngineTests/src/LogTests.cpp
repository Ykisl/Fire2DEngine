#include "Suites.h"
#include "TestHarness.h"
#include <Fire2D/Core/LogCapture.h>
#include <thread>

void RunLogTests() {
    using namespace Fire2D;
    Test::Suite suite("Log capture");
    const auto previous = GetLogLevel();
    SetLogLevel(LogLevel::Warn);
    LogCapture all;
    LogCapture disabled(0);
    {
        LogCapture small(2);
        Log(LogLevel::Info, "below threshold");
        Log(LogLevel::Off, "disabled");
        Log(LogLevel::Warn, "same");
        std::thread producer([] {
            std::string text = "same";
            WriteLog(LogChannel::Game, LogLevel::Warn, text);
            WriteLog(LogChannel::Game, LogLevel::Warn, text);
            WriteLog(LogChannel::Game, LogLevel::Error, text);
        });
        producer.join();
        auto entries = small.Drain();
        CHECK(entries.size() == 2);
        if (entries.size() == 2) {
            CHECK(entries.front().channel == LogChannel::Game);
            CHECK(entries.front().message == "same");
            CHECK(entries.front().count == 2);
            CHECK(entries.back().level == LogLevel::Error);
            CHECK(entries.back().count == 1);
        }
        CHECK(small.Drain().empty());
    }
    WriteLog(LogChannel::Editor, LogLevel::Warn, "editor");
    SetLogLevel(LogLevel::Off);
    Log(LogLevel::Error, "suppressed");
    auto entries = all.Drain();
    CHECK(entries.size() == 4);
    if (entries.size() == 4) {
        CHECK(entries.front().channel == LogChannel::Engine);
        CHECK(entries.front().count == 1);
        CHECK(entries.back().channel == LogChannel::Editor);
    }
    CHECK(disabled.Drain().empty());
    SetLogLevel(LogLevel::Info);
    {
        std::string file = "Assets/Player.cpp";
        WriteLog(LogChannel::Game, LogLevel::Info, "tick", file, 11);
        WriteLog(LogChannel::Game, LogLevel::Info, "tick", file, 11);
        WriteLog(LogChannel::Game, LogLevel::Info, "tick", file, 15);
        file = "Assets/Camera.cpp";
        WriteLog(LogChannel::Game, LogLevel::Info, "tick", file, 15);
    }
    auto sites = all.Drain();
    CHECK(sites.size() == 3);
    if (sites.size() == 3) {
        CHECK(sites.front().file == "Assets/Player.cpp");
        CHECK(sites.front().line == 11);
        CHECK(sites.front().count == 2);
        CHECK(sites[1].line == 15);
        CHECK(sites.back().file == "Assets/Camera.cpp");
    }
    SetLogLevel(previous);
}
