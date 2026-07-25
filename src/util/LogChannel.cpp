#include "LogChannel.hpp"

/**
 * @brief Construct a new Log Channel object
 * 
 * Default constructor for Log Channel instantiation.
 * Sets the internal values to the following defaults:
 * Sets the output stream to std::cout, sets the prefix
 * and suffix to "" (an empty string), sets the channel
 * status as active.
 */
LogChannel::LogChannel() :
_stream(&std::cout), _prefix(""), _suffix(""), _active(true), _noPrefix(false) {
    //This space is intentionally left blank.
}

/**
 * @brief Construct a new Log Channel object
 * 
 * Create a new Log Channel with full control over
 * its internal attributes. If omitted, they will
 * be set to their default values (see default
 * constructor)
 *
 * @param stream Stream the channel writes to
 * @param prefix Prefix to prepend to written data
 * @param suffix Suffix to append to written data
 * @param active Active status of the channel
 */
LogChannel::LogChannel(std::ostream &stream, const std::string &prefix, const std::string &suffix, bool active) :
_stream(&stream), _prefix(const_cast<std::string&>(prefix)), _suffix(const_cast<std::string&>(suffix)), _active(active), _noPrefix(false) {
    //This space is intentionally left blank.
}

/**
 * @brief Construct a new Log Channel object
 * 
 * Create a Log Channel object by copying an existing
 * LogChannel object. Creates a deep copy of the
 * internal values.
 *
 * @param other Log Channel object to copy
 */
LogChannel::LogChannel(const LogChannel &other) :
_stream(other._stream), _prefix(other._prefix), _suffix(other._suffix), _active(other._active), _noPrefix(other._noPrefix) {
    //This space is intentionally left blank.
}

/**
 * @brief Assign a Log Channel object
 *
 * Assign a Log Channel object to another LogChannel
 * object by turning it into a deep copy of the source
 * object.
 * 
 * @param other Source object to copy from
 * @return Modified instance that has been assigned as a deep copy
 */
LogChannel &LogChannel::operator=(const LogChannel &other) {
    if (this == &other)
        return (*this);

    _stream = other._stream;
    _prefix = other._prefix;
    _suffix = other._suffix;
    _active = other._active;
    _noPrefix = other._noPrefix;
    return (*this);
}

/**
 * @brief Generate a current timestamp string
 *
 * Returns the current local time formatted as [YYYY-MM-DDTHH-MM-SS].
 *
 * @return std::string The formatted timestamp
 */
std::string LogChannel::_timestamp() const {
    std::time_t t = std::time(NULL);
    std::tm *tm = std::localtime(&t);
    char buf[64];
    std::strftime(buf, sizeof(buf), "[%Y-%m-%dT%H-%M-%S] ", tm);
    return (std::string(buf));
}

/**
 * @brief Destroy the Log Channel object
 * 
 * Destroy a Log Channel object. This does not
 * close the stream the channel was writing to.
 */
LogChannel::~LogChannel() {
    //This space is intentionally left blank.
}

/**
 * @brief Get the LogChannel's output stream
 * 
 * Get the pointer the Log Channel uses to write
 * to its output stream.
 *
 * @return Pointer to the Log Channel's output stream 
 */
std::ostream *LogChannel::getStream() const {
    return (_stream);
}

/**
 * @brief Get the Log Channel's prefix
 *
 * Get a copy of the prefix the Log Channel
 * prepends to its messaages before writing
 * them to its output stream.
 * 
 * @return The Log Channel's prefix
 */
std::string LogChannel::getPrefix() const {
    return (_prefix);
}

/**
 * @brief Set the Log Channel's prefix
 *
 * Set the Log Channel's prefix to a copy
 * of the given string.
 * 
 * @param prefix Prefix the channel will use
 */
void LogChannel::setPrefix(const std::string &prefix) {
    _prefix = prefix;
}

/**
 * @brief Get the Log Channel's suffix
 * 
 * Get a copy of the suffix the Log Channel
 * appends to its messages after writing
 * them to its output stream.
 *
 * @return The Log Channel's suffix
*/
std::string LogChannel::getSuffix() const {
    return (_suffix);
}

/**
 * @brief Set the Log Channel's suffix
 *
 * Set the Log Channel's suffix to a copy
 * of the given string.
 * 
 * @param suffix Suffix the channel will use
 */
void LogChannel::setSuffix(const std::string &suffix) {
    _suffix = suffix;
}

/**
 * @brief Check if the Log Channel is active
 * 
 * Check if the channel is active and
 * therefore writing messages to its
 * output stream.
 *
 * @return The active status of the log channel
 * @retval true if the channel is active
 * @retval false if the channel is not active 
 */
bool LogChannel::isActive() const {
    return (_active);
}

/**
 * @brief Set the Log Channel's active status
 * 
 * Set the active status of the Log Channel.
 * If set to true, it will write messages to its
 * output stream. If set to false, it will not.
 *
 * @param active New active status
 */
void LogChannel::setActive(bool active) {
    _active = active;
}

/**
 * @brief Write a stream operator to a log channel
 * 
 * Usually this wouldn't be necessary, but due to the way
 * that @ref LogChannel "log channels" handle their formatting
 * it is necessary to detect std::endl as the message terminator.
 * If std::endl is written to the log channel the message will
 * be terminated with the channel's suffix and the next time
 * something is written to the log channel (that isn't a stream
 * operator) it will prepend the prefix to the new message.
 * This function will not do anything if the channel is
 * deactivated.
 *
 * @param func stream operator
 * @return The log channel that was operated on
 */
LogChannel &LogChannel::operator<<(std::basic_ostream<CharT, Traits>& (*func)(std::basic_ostream<CharT,Traits>&)) {
    if (!_active) {
        return (*this);
    }
    
    if (func == std::endl<CharT, Traits>) {
        *_stream << _suffix;
        _stream->flush();
        _noPrefix = false;
    }
    else if (func == std::flush<CharT, Traits>) {
        _stream->flush();
    }
    else {
        *_stream << func;
    }
    return (*this);
}

/**
 * @brief Write a Log Channel to a stream
 *
 * Writes the contents of a Log Channel to a stream,
 * inserting the raw data of its output stream into
 * the stream. This function will not insert anything
 * if the channel is inactive.
 *
 * @relates LogChannel
 * 
 * @param channel LogChannel to write
 * @param stream Stream to write into
 * @return Reference to the stream
 */
std::ostream &operator<<(std::ostream &stream, const LogChannel &channel) {
    if (!channel.isActive()) {
        return (stream);
    }
    stream << channel.getStream();
    return (stream);
}
