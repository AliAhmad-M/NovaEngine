#include <Core/Debug.h>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>

using namespace Nova;

std::vector<LogEntry> Debug::s_entries;
std::mutex            Debug::s_mutex;
Debug::LogSinkFn      Debug::s_boundSink = nullptr;

void Debug::BindSink(LogSinkFn sink)
{
    s_boundSink = sink;
}

void Debug::PushRaw(LogLevel level, const char* message)
{
    if (!message) return;

    if (s_boundSink)
    {
        s_boundSink(level, message);
        return;
    }

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_entries.push_back({ level, std::string(message) });
        if (s_entries.size() > 500)
            s_entries.erase(s_entries.begin());
    }

    switch (level)
    {
    case LogLevel::Info:
        fprintf(stdout, "[INFO]: %s\n", message);
        break;
    case LogLevel::Warn:
        fprintf(stderr, "[WARN]: %s\n", message);
        break;
    case LogLevel::Error:
        fprintf(stderr, "[ERROR]: %s\n", message);
        break;
    default:
        fprintf(stdout, "%s\n", message);
        break;
    }
}

std::vector<LogEntry> Debug::CopyEntries()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_entries;
}

void Debug::Clear()
{
    std::lock_guard<std::mutex> lock(s_mutex);
    s_entries.clear();
}

void Debug::pushEntry(LogLevel level, const char* format, va_list args)
{
    char buf[2048];
    vsnprintf(buf, sizeof(buf), format, args);
    PushRaw(level, buf);
}

void Debug::Log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    pushEntry(LogLevel::Log, format, args);
    va_end(args);
}

void Debug::LogInfo(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    pushEntry(LogLevel::Info, format, args);
    va_end(args);
}

void Debug::LogWarn(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    pushEntry(LogLevel::Warn, format, args);
    va_end(args);
}

void Debug::LogError(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    pushEntry(LogLevel::Error, format, args);
    va_end(args);
}

void Debug::LogErrorAndExit(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    pushEntry(LogLevel::Error, format, args);
    va_end(args);

    exit(1);
}