#ifndef CHANNEL_HPP
/**
 * @brief Include guard
 * 
 * Include guard to prevent including the header multiple times.
 * The preprocessor will not care and paste the file 17 times
 * anyways but at least the compiler will only see a single
 * definition of each element of the header.
 */
# define CHANNEL_HPP

/**
 * @defgroup Channels Channels
 * @ingroup Networking
 * @brief IRC channel management
 *
 * Channels are where all the user interaction on an
 * IRC server will happen. When users connect to a server,
 * they will need to join a channel in order to start talking
 * with other users. Messages sent within a channel will not
 * be received by users that are not inside said channel and
 * messages sent outside a channel can not be received by users
 * inside it. The only exception to this rule would be private
 * messages, which are only sent to the user they are directed to.
 */

#include "Client.hpp"
#include <map>
#include <ostream>
#include <list>

/**
 * @brief A channel that users can join.
 *
 * Users that connect to a server need to join a channel
 * before they can start talking. These channels are identified
 * by a name and a prefix, which can modify their behaviour.
 *
 * @ingroup Channels
 */
class Channel {
    public:
        /**
         * @brief The different types of channels
         *
         * Currently there are four types of channels which
         * are all identified by the channel prefix.
         * 
         * Regular channels are the default channel type and
         * are known to all servers in the network.
         *
         * Local channels are exclusive to the server they
         * are created on and do not get shared with
         * the other servers in the network.
         *
         * NoMode channels have all their modes unset and
         * locked. The only channel mode that is set is 't'.
         *
         * IOwn channels set the person that created them
         * as their owner which has elevated rights over
         * channel operators.
         */
        enum Type {
            TINVAL = '\0', /**< Error/null value*/
            REGULAR = '#', /**< Regular type*/
            LOCAL = '&', /**< Local type*/
            NOMODE = '+', /**< NoMode type*/
            IOWN = '!' /**< IOwn type*/
        };

        /**
         * @brief The different (allowed) channel modes
         * 
         * The channel modes are equivalent to its settings.
         * There are 10 channel modes in the IRC standard,
         * but the subject only mandates the following 5.
         *
         * The InviteOnly mode specifies that a user must have
         * received an invite before being able to join the channel.
         *
         * The ProtectedTopic mode sets/unsets operator restrictions
         * on the TOPIC command, only allowing channel operators to
         * use it if it is set.
         *
         * The Key mode sets and unsets a key (password) that is
         * required to be able to join the channel.
         *
         * The Operator mode gives and takes operator privileges
         * from users.
         *
         * The UserLimit mode sets/unsets a limit of how many
         * users are allowed to join the channel.
         */
        enum Mode {
            MINVAL = '\0', /**< Error/null value*/
            INVITEONLY = 'i', /**< InviteOnly mode*/
            PROTECTEDTOPIC = 't', /**< ProtectedTopic mode*/
            KEY = 'k', /**< Key mode*/
            OPERATOR = 'o', /**< Operator mode*/
            USERLIMIT = 'l' /**< UserLimit mode*/
        };

    private:
        Channel();
        Channel(const Channel &);
        Channel &operator=(const Channel &);

        Client *getUser(int fd) const;
        bool setName(std::string &name);
        void setPrefix(Channel::Type &prefix);

        std::map<int, Client *> _users;
        std::string _name;
        std::string _topic;

        bool _markedForDeath;

        std::string _owner;
        std::list<int> _operators;
        std::pair<bool, std::list<int> > _inviteonly;
        bool _protectedTopic;
        std::pair<bool, std::string> _key;
        std::pair<bool, unsigned int> _userlimit;
    
    public:
        explicit Channel(const std::string &name);
        ~Channel();

        const std::map<int, Client*> &getUsers() const;
        Client *getUserByNick(std::string nick) const;
        bool hasUser(int fd) const;

        void addUser(Client *newUser);
        void rmUser(Client *user, const std::string &notifyLine = "");
        void rmUser(int fd, const std::string &notifyLine = "");

        void broadcast(const std::string &msg);

        std::string getName() const;

        Channel::Type getPrefix() const;

        std::string getTopic() const;
        void setTopic(std::string &topic);

        void setMode(Channel::Mode &mode, bool active);
        bool isModeSet(Channel::Mode &mode) const;

        bool isOperator(Client *client) const;
        void addOperator(Client *client);
        void rmOperator(Client *client);

        void invite(Client *client);
        bool isInvited(Client *client) const;

        void setKey(std::string &key);
        std::string getKey() const;
        void clearKey();

        int getUserLimit() const;
        void setUserLimit(int &ulimit);
        void clearUserLimit();

        void markForDeath();
        bool isMarkedForDeath() const;
};

std::ostream &operator<<(std::ostream &stream, const Channel &channel);

#endif //CHANNEL_HPP
