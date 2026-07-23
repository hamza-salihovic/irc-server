#include "Logger.hpp"

unsigned char Logger::_logLevel = LOGLVL_INFO;

/**
 * @brief The error channel
 * 
 * The logger's error channel. Can be written to at any
 * time but will only output if the log level is 
 * @ref LOGLVL_ERROR or greater. Use this channel to
 * display fatal errors that force the program to
 * terminate immediately.
 */
LogChannel Logger::error = LogChannel(std::cerr, "\033[1;37;101m[ERROR]\033[0m ", "\033[0m\n", Logger::getLogLevel() >= LOGLVL_ERROR);

/**
 * @brief The warning channel
 * 
 * The logger's warning channel. Can be written to at any
 * time but will only output if the log level is 
 * @ref LOGLVL_WARN or greater. Use this channel to
 * display recoverable errors that do not cause
 * premature program termination.
 */
LogChannel Logger::warn = LogChannel(std::cerr, "\033[1;39;103m[WARN]\033[0m ", "\033[0m\n", Logger::getLogLevel() >= LOGLVL_WARN);

/**
 * @brief The info channel
 * 
 * The logger's info channel. Can be written to at any
 * time but will only output if the log level is 
 * @ref LOGLVL_INFO or greater. Use this channel to
 * display informational messages.
 */
LogChannel Logger::info = LogChannel(std::cout, "\033[1;37;44m[INFO]\033[0m ", "\033[0m\n", Logger::getLogLevel() >= LOGLVL_INFO);

/**
 * @brief The debug channel
 * 
 * The logger's debug channel. Can be written to at any
 * time but will only output if the log level is 
 * @ref LOGLVL_DEBUG or greater. Use this channel to
 * display debug messages that should be hidden
 * during regular operation.
 */
LogChannel Logger::debug = LogChannel(std::cout, "\033[0m[DEBUG]\033[0m ", "\033[0m\n", Logger::getLogLevel() >= LOGLVL_DEBUG);

/**
 * @brief Construct a new Logger object
 * 
 * This constructor is private and therefore inaccessible.
 */
Logger::Logger() {

}

/**
 * @brief Construct a new Logger object
 * 
 * This constructor is private and therefore inaccessible.
 */
Logger::Logger(const Logger &other) {
    (void)other;
}

/**
 * @brief Assign a Logger object
 * 
 * This operator overload is private and therefore inaccessible.
 */
Logger &Logger::operator=(const Logger &other) {
    (void)other;
    return (*this);
}

/**
 * @brief Destroy a Logger object
 * 
 * This destructor is private and therefore inaccessible.
 */
Logger::~Logger() {
    //This space is intentionally left blank.
}

/**
 * @brief Get the logger's log level
 *
 * Get the @ref Logger "Logger's" current log level.
 * This method uses a character to return a number value
 * to save space as there will definitely not be more than
 * 256 log levels.
 * 
 * @return The logger's log level.
 */
char Logger::getLogLevel() {
    return (_logLevel);
}

/**
 * @brief Set the logger's log level
 *
 * Set the @ref Logger "Logger's" current log level.
 * This method takes a character to represent a 
 * number value to save space as there will definitely
 * not be more than 256 log levels.
 * 
 * @param level New log level
 */
void Logger::setLogLevel(unsigned char level) {
    _logLevel = level;
    Logger::error.setActive(level >= LOGLVL_ERROR);
    Logger::warn.setActive(level >= LOGLVL_WARN);
    Logger::info.setActive(level >= LOGLVL_INFO);
    Logger::debug.setActive(level >= LOGLVL_DEBUG);
}
