#pragma once
#include <string>
#include <vector>
#include <mutex>

namespace Nova
{
    /**
     * @brief Defines severity levels for debug log messages.
     */
    enum class LogLevel { Log, Info, Warn, Error };

    /**
     * @brief Stores a single log entry with its severity and message text.
     */
    struct LogEntry
    {
        LogLevel    level;
        std::string message;
    };

    /**
     * @brief Provides static logging utilities and in-memory log storage.
     */
    class Debug
    {
    public:
        using LogSinkFn = void(*)(LogLevel level, const char* message);

        /**
         * @brief Binds an external log sink callback (used across EXE/DLL boundary).
         * @param sink Callback receiving formatted log messages, or nullptr to unbind.
         */
        static void BindSink(LogSinkFn sink);

        /**
         * @brief Pushes a pre-formatted log entry directly into storage and stdout/stderr.
         * @param level Severity level of the entry.
         * @param message Null-terminated message string.
         */
        static void PushRaw(LogLevel level, const char* message);

        /**
         * @brief Logs a formatted message at the default log level.
         * @param format printf-style format string.
         */
        static void Log(const char* format, ...);

        /**
         * @brief Logs a formatted informational message.
         * @param format printf-style format string.
         */
        static void LogInfo(const char* format, ...);

        /**
         * @brief Logs a formatted warning message.
         * @param format printf-style format string.
         */
        static void LogWarn(const char* format, ...);

        /**
         * @brief Logs a formatted error message.
         * @param format printf-style format string.
         */
        static void LogError(const char* format, ...);

        /**
         * @brief Logs a formatted error message and terminates the process.
         * @param format printf-style format string.
         */
        static void LogErrorAndExit(const char* format, ...);

        /**
         * @brief Returns the stored log entries.
         * @return Const reference to the log entry collection.
         */
        static const std::vector<LogEntry>& GetEntries() { return s_entries; }

        /**
         * @brief Returns a thread-safe snapshot of stored log entries.
         */
        static std::vector<LogEntry> CopyEntries();

        /**
         * @brief Clears all stored log entries.
         */
        static void Clear();

    private:
        /**
         * @brief Formats and stores a log entry.
         * @param level Severity level of the entry.
         * @param format printf-style format string.
         * @param args Variadic argument list matching the format string.
         */
        static void pushEntry(LogLevel level, const char* format, va_list args);
        static std::vector<LogEntry> s_entries;
        static std::mutex            s_mutex;
        static LogSinkFn             s_boundSink;
    };
}