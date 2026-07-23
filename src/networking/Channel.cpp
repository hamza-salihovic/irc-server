#include "Channel.hpp"
#include "../util/Logger.hpp"
#include "../util/IrcCase.hpp"
#include "NetworkHost.hpp"
#include "Client.hpp"

/**
 * @brief Construct a new Channel object
 *
 * Create a new channel with a set name.
 * The name of a channel must start with a single character
 * prefix that is either '&', '#', '+' or '!' and most not be
 * longer thant 50 characters (prefix included). The channel
 * name must also not contain any of the following characters:
 * space (' ', ascii 32), comma (',', ascii 44), bell ('\\a', ascii 7).
 * If these conditions are not fulfilled this constructor will throw an
 * error.
 *
 * @param name Channel name
 *
 * @exception std::runtime_error Thrown if the channel name is invalid
 */
Channel::Channel(const std::string &name) {
    if (setName(const_cast<std::string&>(name))) {
        throw std::runtime_error("Cannot create channel with invalid name!");
    }
    _inviteonly.first = false;
    _protectedTopic = false;
    _markedForDeath = false;
}

/**

 * @brief Destroy the Channel object
 * 
 * Destroy a channel.
 */
Channel::~Channel() {
    //This space is intentionally left blank.
}

/**
 * @brief Get a map of all users in the channel
 *
 * Create a copy of the internal user map and return it.
 * The keys are the socket fds and the values the pointers
 * to the clients.
 * 
 * @return Map of all users in the channel 
 */
const std::map<int, Client*> &Channel::getUsers() const {
    return (_users);
}

/**
 * @brief Get a user identified by its socket fd
 * 
 * Get a user in the channel identified by its socket
 * fd.
 *
 * @param fd Socket fd of the user 
 * @return The requested user
 * @retval NULL If the user is not in the channel
 */
Client *Channel::getUser(int fd) const {
    std::map<int, Client*>::const_iterator user = _users.find(fd);
    if (user == _users.end())
        return (NULL);
    if (user->second->isMarkedForDeath()) {
        return (NULL);
    }
    return (user->second);
}

/**
 * @brief Get a user identified by its nick
 *
 * Get a user in the channel identified by its nick.
 * 
 * @param mask Nick of the user to search for
 * @return The requested user
 * @retval NULL If the user is not in the channel
 */
Client *Channel::getUserByNick(std::string nick) const {
    const std::string key = ircToLower(nick);
    for (std::map<int, Client*>::const_iterator iter = _users.begin(); iter != _users.end(); ++iter) {
        if (iter->second && !iter->second->isMarkedForDeath()
            && ircToLower(iter->second->nick) == key) {
            return (iter->second);
        }
    }
    return (NULL);
}

/**
 * @brief Check if a channel has the requested user
 * @deprecated This method is unused and may be deleted in future versions.
 * 
 * Returns @ref Channel::getUser "getUser"(fd).
 *
 * @param fd Client socket
 * @return The client if it was found
 * @retval NULL if the client was not found in the channel
 */
bool Channel::hasUser(int fd) const {
    return (getUser(fd) != NULL);
}

/**
 * @brief Add a user to the channel
 * 
 * Add a client as a user to the channel.
 * If the client has already joined the channel
 * this will fail silently.
 *
 * @param newUser User to add to the channel
 */
void Channel::addUser(Client *newUser) {
    if (_users.find(newUser->getSocket()) != _users.end()) {
        Logger::warn << "Cannot add duplicate user " << *newUser << " to channel " << *this << "!" << std::endl;
        return;
    }
    _users[newUser->getSocket()] = newUser;
}

/**
 * @brief Remove a user from the channel
 *
 * Remove a user from the channel.
 * If the user hasn't joined the channel this
 * will fail silently.
 *
 * @param user User to remove from the channel
 * @param notifyLine Message to broadcast to the remaining users
 * after the removal (empty for no notification)
 */
void Channel::rmUser(Client *user, const std::string &notifyLine) {
    if (user == NULL) {
        Logger::warn << "Cannot remove NULL user" << std::endl;
        return;
    }
    rmUser(user->getSocket(), notifyLine);
}

/**
 * @brief Remove a user from the channel
 *
 * Remove a user from the channel using its
 * socket fd as an identifier. If the user
 * hasn't joined the channel this will fail silently.
 *
 * If notifyLine is not empty it is broadcast to the remaining
 * users after the removal. The removed user does not receive it;
 * send them their own confirmation directly if they need one.
 *
 *
 * @param fd Socket fd of the user to remove
 * @param notifyLine Message to broadcast to the remaining users
 * after the removal (empty for no notification)
 */
void Channel::rmUser(int fd, const std::string &notifyLine) {
    if (_users.find(fd) == _users.end()) {
        Logger::warn << "User with socket " << fd << " is not in channel " << *this << " and cannot be removed." << std::endl;
        return;
    }
    _users.erase(_users.find(fd));
    for (std::list<int>::iterator iter = _operators.begin(); iter != _operators.end(); ) {
        if (*iter == fd)
            iter = _operators.erase(iter);
        else
            ++iter;
    }

    if (!notifyLine.empty())
        broadcast(notifyLine);

}

/**
 * @brief Broadcast a message to all clients in the channel
 *
 * Queue a message to be sent to all users that are connected
 * to the channel. Actually sending the message will have to be
 * done through @ref Channel::send "send()".
 * 
 * @param msg Message to broadcast
 */
void Channel::broadcast(const std::string &msg) {
    for (std::map<int, Client*>::iterator iter = _users.begin(); iter != _users.end(); ++iter) {
        if (iter->second && !iter->second->isMarkedForDeath())
            g_host.enqueueSend(iter->second, msg);
    }
}

/**
 * @brief Get the channel name
 *
 * Get the name of the channel, including
 * its prefix.
 * 
 * @return The name of the channel. 
 */
std::string Channel::getName() const {
    return (_name);
}

/**
 * @brief Set the channel name
 *
 * Set the name of the channel to a desired string.
 * The channel name must start with a prefix and be
 * at most 50 characters long (prefix included). The
 * channel name (without the prefix) must not be empty,
 * effectively givint it a minimum length of 2 characters.
 * The channel prefix must be either '&', '#', '+' or '!'.
 * The channel name must not contain any spaces (ascii 32),
 * commas (ascii 44) or bell characters (ascii 7).
 * If the new name does not fullfill all of these conditions
 * the channel name will not be changed.
 * 
 * @param name New channel name
 * @return The success status of changing the channel's name
 * @retval true If there was an error setting the name
 * @retval false If the name was set correctly
 */
bool Channel::setName(std::string &name) {
    if (name.size() < 2 || name.size() > 50) {
        Logger::warn << "Invalid channel name \"" << name << "\" wiith size " << name.size() << std::endl;
        return 1;
    }

    char prefix = name[0];
    if (prefix != '&' && prefix != '#' && prefix != '+' && prefix != '!') {
        Logger::warn << "Invalid channel prefix \'" << prefix << "\'" << std::endl;
        return 1;
    }

    for (size_t i = 1; i < name.size(); ++i) {
        if (name[i] == ' ' || name[i] == '\a' || name[i] == ',') {
            Logger::warn << "Channel name contains illegal \"" << name[i] << "\" (ascii " << static_cast<int>(name[i]) << ")character" << std::endl;
            return 1;
        }
    }
    _name = name;
    return 0;
}

/**
 * @brief Get the channel prefix
 * 
 * Get the channel prefix which is the
 * first character of its name.
 *
 * @return The channel prefix.
 * @retval Channel::Type::TINVAL If the prefix is unknown or not set.
 */
Channel::Type Channel::getPrefix() const {
    switch (_name[0]) {
        case '#': return REGULAR;
        case '&': return LOCAL;
        case '+': return NOMODE;
        case '!': return IOWN;
        default: return TINVAL;
    }
}

/**
 * @brief Set the channel prefix
 * 
 * Change the channel prefix to a desired type.
 * The new must not be Channel::Type::TINVAL and
 * the function with fail silently if it is.
 *
 * @param prefix 
 */
void Channel::setPrefix(Channel::Type &prefix) {
    if (prefix == TINVAL) {
        return;
    }
    _name[0] = static_cast<char>(prefix);
}

/**
 * @brief Get the channel topic
 * 
 * Get the currently set channel topic.
 *
 * @return The current channel topic.
 */
std::string Channel::getTopic() const {
    return (_topic);
}

/**
 * @brief Set the channel topic
 *
 * Sets the channel topic to a given string.
 * 
 * @param topic New topic
 */
void Channel::setTopic(std::string &topic) {
    _topic = topic;
}

/**
 * @brief Activate/deactivate a channel mode
 *
 * Sets the activation booleans of compatible channel
 * modes. Channel modes that need additional data
 * to be set can be modified through their respective
 * methods.
 *
 * The operator channel mode cannot be set and attempting
 * to set it will do nothing.
 * 
 * @param mode Channel mode to set 
 * @param active Boolean to set the mode to
 */
void Channel::setMode(Channel::Mode &mode, bool active) {
    switch (mode) {
        case INVITEONLY: {
            _inviteonly.first = active;
            return;
        }
        case PROTECTEDTOPIC: {
            _protectedTopic = active;
            return;
        }
        case KEY: {
            _key.first = active;
            return;
        }
        case USERLIMIT: {
            _userlimit.first = active;
            return;
        }
        default: return;
    }
}

/**
 * @brief Query activateable channel modes
 *
 * Query the activation booleans of compatible channel
 * modes. Channel modes that have additional data
 * associated can have these queried through their
 * respective methods.
 *
 * The operator channel mode cannot be queried through
 * this function and will return false
 * 
 * @param mode 
 * @return The activation boolean of the requested channel mode
 * @retval false Always returns false for OPERATOR and MINVAL.
 */
bool Channel::isModeSet(Channel::Mode &mode) const {
    switch (mode) {
        case INVITEONLY: return (_inviteonly.first);
        case PROTECTEDTOPIC: return (_protectedTopic);
        case KEY: return (_key.first);
        case USERLIMIT: return (_userlimit.first);
        default: return (false);
    }
}

/**
 * @brief Check if a user is a channel operator
 *
 * Checks if a user is a channel operator by matching
 * their mask against the internal operator list.
 * 
 * @param client User to check for
 * @return true if the user is an operator, false otherwise.
 */
bool Channel::isOperator(Client *client) const {
    if (client == NULL)
        return (false);
    for (std::list<int>::const_iterator iter = _operators.begin(); iter != _operators.end(); ++iter) {
        if (*iter == client->getSocket())
            return (true);
        }
    return (false);
}

/**
 * @brief Add a user as a channel operator
 *
 * Add a user as a channel operator, adding them
 * to the internal operator list. If the user
 * is already an operator this will fail silently.
 * 
 * @param client User to add as an operator
 */
void Channel::addOperator(Client *client) {
    if (isOperator(client)) {
        return;
    }
    _operators.push_back(client->getSocket());
}

/**
 * @brief Remobe a user as a channel operator
 * 
 * Remobe a user as a channel operator, removing them
 * from the internal operator list. If the user
 * is not an operator to begin with this will fail
 * silently. This method always iterates the entire list
 * to check for duplicates.
 *
 * @param client User to remove as operator
 */
void Channel::rmOperator(Client *client) {
    if (client == NULL)
        return;
    for (std::list<int>::iterator iter = _operators.begin(); iter != _operators.end(); ) {
        if (*iter == client->getSocket())
            iter = _operators.erase(iter);
        else
            ++iter;
    }
}

/**
 * @brief Invite a user to the channel
 *
 * Invite the user to the channel. If the user is already invited,
 * this will fail silently.
 *
 * @param client User to invite
 */
void Channel::invite(Client *client) {
    if (client == NULL || isInvited(client))
        return;
    _inviteonly.second.push_back(client->getSocket());
}

/**
 * @brief Check if a user is invited to the channel
 *
 * @param client User to check
 * @return Returns true if the user is invited,
 * false otherwise.
 */
bool Channel::isInvited(Client *client) const {
    if (client == NULL)
        return (false);
    for (std::list<int>::const_iterator iter = _inviteonly.second.begin(); iter != _inviteonly.second.end(); ++iter) {
        if (*iter == client->getSocket())
            return (true);
    }
    return (false);
}

/**
 * @brief Set the channel key
 *
 * Set the channel's key (password) to a desired
 * string.
 * 
 * @param key New channel key 
 */
void Channel::setKey(std::string &key) {
    _key.second = key;
}

/**
 * @brief Get the channel key
 *
 * Get the channel's current key (password).
 * 
 * @return Copy of the current channel key
 */
std::string Channel::getKey() const {
    return (_key.second);
}

/**
 * @brief Clear the channel key
 *
 * Shorthand to set the channel key
 * to "" (an empty string).
 */
void Channel::clearKey() {
    std::string empty("");
    setKey(empty);
}

/**
 * @brief Get the channel's user limit
 *
 * Get the current maximum amount of users
 * that are allowed in the channel.
 * 
 * @return The channel's user limit
 */
int Channel::getUserLimit() const {
    return (_userlimit.second);
}

/**
 * @brief Set the channel's user limit
 *
 * Set the maximum amount of users that are
 * allowed in the channel.
 * 
 * @param ulimit New user limit
 */
void Channel::setUserLimit(int &ulimit) {
    _userlimit.second = ulimit;
}

/**
 * @brief Clears the user limit
 * @deprecated This method is obsolete and may be removed in future versions.
 *
 * Clears the user limit by setting it to
 * UINT_MAX (4.294.967.295). THIS DOES NOT
 * DISABLE THE USER LIMIT!
 */
void Channel::clearUserLimit() {
    _userlimit.second = static_cast<unsigned int>(-1);
}


void Channel::markForDeath() {
    _markedForDeath = true;
}

bool Channel::isMarkedForDeath() const {
    return (_markedForDeath);
}

/**
 * @brief Write a channel to an ostream
 *
 * Write a channel's name to an ostream in the following
 * format: "#name[users]" where '#' is the channel prefix,
 * 'name' is the channel name and 'users' is the number
 * of users in the channel.
 * 
 * @relates Channel
 *
 * @param stream Stream to write to
 * @param channel Channel to write to the stream
 * @return The modified stream
 */
std::ostream &operator<<(std::ostream &stream, const Channel &channel) {
    stream << channel.getName();
    stream << "[" << channel.getUsers().size() << "]";
    return (stream);
}
