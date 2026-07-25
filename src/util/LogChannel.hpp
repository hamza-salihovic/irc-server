#ifndef LOGCHANNEL_HPP
/**
 * @brief Include Guard
 * 
 * Include guard to prevent including the header multiple times.
 * The preprocessor will not care and paste the file 17 times
 * anyways but at least the compiler will only see a single
 * definition of each element of the header.
 */
# define LOGCHANNEL_HPP

#include <iostream>
#include <ctime>

#define LOGC_DEFAULT_CHANNEL std::cout

/**
 * @brief A channel inside the logger that can be written to.
 * 
 * LogChannels are wrappers for std::ostream that add a user defined
 * prefix and suffix when written to. Channels can be toggled off to
 * prevent writing to them.
 *
 * @ingroup Logging
 */
class LogChannel {
    private:
        std::ostream *_stream;
        std::string _prefix;
        std::string _suffix;
        bool _active;
        bool _noPrefix;

        std::string _timestamp() const;

    public:
        typedef char CharT;
        typedef std::char_traits<CharT> Traits;

        LogChannel();
        explicit LogChannel(std::ostream &stream = std::cout, const std::string &prefix = "", const std::string &suffix = "", const bool active = true);
        LogChannel(const LogChannel &other);
        LogChannel &operator=(const LogChannel &other);
        ~LogChannel();
    
        std::ostream *getStream() const;

        std::string getPrefix() const;
        void setPrefix(const std::string &prefix);

        std::string getSuffix() const;
        void setSuffix(const std::string &suffix);

        bool isActive() const;
        void setActive(bool active);

        LogChannel &operator<<(std::basic_ostream<CharT, Traits>& (*func)(std::basic_ostream<CharT,Traits>&));

        /**
         * @brief Write data to a log channel
         *
         * Template function to write an object of any type
         * to a @ref LogChannel "log channel". The object
         * is expected to have an overloaded stream insertion
         * operator for std::ostream&. This function will not
         * do anything if the channel is deactivated.
         * 
         * @tparam T Type of the object to write into the channel
         * @param stuff Object to write into the channel
         * @return LogChannel& 
         * @retval *this The log channel that was written to
         */
        template <typename T>
        LogChannel &operator<<(const T &stuff) {
            if (!_active) {
                return (*this);
            }
            if (!_noPrefix) {
                *_stream << _timestamp() << _prefix;
            }
            *_stream << stuff;
            _noPrefix = true;
            return (*this);
        }
};

std::ostream &operator<<(std::ostream &stream, const LogChannel &channel);

#endif //LOGCHANNEL_HPP