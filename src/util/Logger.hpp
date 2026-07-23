#ifndef LOGGER_HPP
/**
 * @brief Include Guard
 * 
 * Include guard to prevent including the header multiple times.
 * The preprocessor will not care and paste the file 17 times
 * anyways but at least the compiler will only see a single
 * definition of each element of the header.
 */
# define LOGGER_HPP

/**
 * @defgroup Logging Logging
 * @brief Logging utilities
 *
 * A set of utilities to help manage program
 * output and log messages.
 * 
 * The @ref Logger "logger" contains a set of @ref LogChannel "log channels"
 * that can be written to as if they were streams, but add a channel-specific
 * prefix and suffix. These channels can be configured to reference any
 * std::ostream type stream which they output log messages to and can be
 * turned on and off using the logger's @ref LogLevels "log level".
 *
 * It is important to note that the logger, or, more accurately, the log
 * channels, differentiate messages by looking for std::endl. They will
 * prepend the channel prefix only on the first stream insertion and
 * append the channel suffix only when encountering std::endl. Only after
 * that will they prepend the channel prefix again. This also means that
 * more complex or multiline messages can be written to a log channel
 * without it interfering as long as you do not write std::endl.
 * @code {.cpp}
 * Logger::info << "This is an informational message." << std::endl; //This will be written as one message.
 *
 * Logger::info << "These are the avaliable log channels:\n"; //no std::endl means no message termination
 * Logger::info << "- error\n";
 * Logger::info << "- warn\n";
 * Logger::info << "- info\n";
 * Logger::info << "- debug" << std:.endl; //only now the message ends
 * @endcode
 *
 * To correctly insert into the log channels, your object needs a valid
 * stream insertion operator that takes a const reference to the object
 * and inserts into an std::ostream reference.
 * @code {.cpp}
 * #include "Logger.hpp"
 * 
 * class MyClass {
 *      //...
 * };
 * 
 * //this is needed to correctly use the logger
 * std::ostream &operator<<(std::ostream &stream, const MyClass &class) {
 *      //...
 *      return (stream);
 * }
 * 
 * MyClass object; //Create a new MyClass object
 *
 * Logger::info << object << std:.endl; //With the above code this will work
 * @endcode
 */

/**
 * @defgroup LogLevels Log levels
 * @ingroup Logging
 * @brief Log levels of the logger
 *
 * Log levels tell the logger which log channels you want to be
 * active and which you don't. All channels can be written to at
 * all times, but the output will be supressed if they are not active.
 *
 * Log levels currently use a set of ascending unsigned 8-bit numbers
 * to distuinguish themselves and are therefore best represented as
 * a character type. Every log level will automatically enable
 * all levels below it (with a smaller number), i.e. the warning
 * level also activates the error level.
 *
 * To add new log levels simply add a preprocessor directive matching
 * the previous log levels and and a corresponding channel in the logger.
 * Do not forget to update @ref Logger::setLogLevel "Logger::setLogLevel()"
 * to correctly activate and deactivate the log channel!
 * When choosing a number for your log level you may choose any integer
 * between LOGLVL_OFF and LOGLVL_ALL. Feel free to change around some of
 * the existing log levels in order to achieve your desired ordering with
 * the exception of LOGLVL_OFF and LOGLVL_ALL which must always be the lowest
 * and highest level respectively.
 *
 * @{
 */

/**
 * @def LOGLVL_OFF
 * @brief Log level OFF
 *
 * This log level turns off all logger output.
 */
#define LOGLVL_OFF 0

/**
 * @def LOGLVL_ERROR
 * @brief Log level ERROR
 *
 * This log level turns on the logger's error
 * output and all levels below it.
 */
#define LOGLVL_ERROR 1

/**
 * @def LOGLVL_WARN
 * @brief Log level WARN
 *
 * This log level turns on the logger's warning
 * output and all levels below it.
 */
#define LOGLVL_WARN 2

/**
 * @def LOGLVL_INFO
 * @brief Log level INFO
 *
 * This log level turns on the logger's info
 * output and all levels below it.
 */
#define LOGLVL_INFO 3

/**
 * @def LOGLVL_DEBUG
 * @brief Log level DEBUG
 *
 * This log level turns on the logger's debug
 * output and all levels below it.
 */
#define LOGLVL_DEBUG 4

/**
 * @def LOGLVL_ALL
 * @brief Log level ALL
 *
 * This log level turns on all logger output.
 */
#define LOGLVL_ALL 255

/**
 * @}
 */

#include "LogChannel.hpp"

/**
 * @brief A logger class to streamline logging.
 *
 * Using the Logger class is the desired way of
 * writing data to the console. It contains a set
 * of static @ref LogChannel "Log Channels" that
 * represent the different log levels. The channels
 * will be toggled on and off according to the
 * logger's log level.
 *
 * The log level is just a number and therefore can
 * be hard to remember, so the following macros exist
 * as shorthands: LOGLVL_OFF, LOGLVL_ERROR, 
 * LOGLVL_WARN, LOGLVL_INFO, LOGLVL_DEBUG, LOGLVL_ALL.
 * They are listed in ascending order, each log level
 * including the ones below it.
 *
 * The logger class cannot be instantiated and
 * all needed members are static because I like
 * writing
 * @code {.cpp}
 * Logger::warn << "message";
 * @endcode 
 * instead of having to do something like 
 * @code {.cpp}
 * Logger logger;
 * logger.warn << "message";
 * @endcode
 *
 * @ingroup Logging
 */
class Logger {
    private:
        Logger();
        Logger(const Logger &other);
        Logger &operator=(const Logger &other);
        ~Logger();

        static unsigned char _logLevel;
    
    public:
        static LogChannel error;
        static LogChannel warn;
        static LogChannel info;
        static LogChannel debug;

        static char getLogLevel();
        static void setLogLevel(unsigned char level);
};

#endif //LOGGER_HPP
