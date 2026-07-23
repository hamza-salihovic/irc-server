#include "Client.hpp"
#include "../util/Logger.hpp"
#include "NetworkHost.hpp"
#include "../messages/Message.hpp"

#include <cstring>
#include <unistd.h>
#include <sys/epoll.h>
#include <cerrno>

/**
 * @brief Construct a new Client object
 * 
 * Instantiate a new client with default values.
 * Sets the pollfd to -1 and initialises the connection
 * status as disconnected.
 */
Client::Client() :
_connected(false),  _markedForDeath(false), _needsEpollOut(false),
_hasEpollFlagChanged(false),  _socket(-1), _events(EPOLLOUT),
registered(false), passReceived(false), nickReceived(false), userReceived(false){
    struct sockaddr tmpaddr;
    addr = tmpaddr;
    addrlen = 0;
    user = "";
    nick = "";
    realname = "";
    passReceived = false;
    nickReceived = false;
    userReceived = false;
    registered = false;
}

/**
 * @brief Destroy the Client object
 * 
 * Destroy a client object, disconnecting it if needed.
 */
Client::~Client() {
    if (_connected) {
        disconnect();
    }
}

/**
 * @brief Connect a client to a socket
 * 
 * Connect a client to an open socket. If the client was
 * already connected this fails silently. Only does a basic
 * invalid fd check to verify the socket exists and fails silently
 * if the socket fd is invalid.
 *
 * @param socketFd Socket to connect the client to
 */
void Client::connect(int socketFd) {
    if (_markedForDeath) {
        Logger::warn << "Cannot connect dead client " << *this << std::endl;
        return;
    }

    if (_connected) {
        Logger::warn << "Cannot connect already connected client " << *this << std::endl;
        return;
    }

    if (socketFd < 0)
        return;

    _socket = socketFd;
    _connected = true;
    Logger::debug << "Connected client " << *this << std::endl;
}

/**
 * @brief Disconnect a client
 *
 * Disconnect a client from its socket. If the client was not
 * connected in the first place this fails silently. This also closes
 * the socket the client was connected to.
 *
 * @exception std::runtime_error Thrown if the socket could not be closed
 */
void Client::disconnect() {
    if (!_connected) {
        Logger::warn << "Cannot disconnect already disconnected client " << *this << std::endl;
        return;
    }

    if (close(_socket) != 0) {
        throw std::runtime_error("Error closing socket fd!");
    }
    _connected = false;
    Logger::debug << "Disconnected client " << *this << std::endl;
}

/**
 * @brief Check if a client is connected
 *
 * Return the connection status of a client.
 *
 * @return The client's connection status
 * @retval true if the client is connected
 * @retval false if the client is not connected 
 */
bool Client::isConnected() const {
    return (_connected);
}

int Client::getSocket() const {
    return (_socket);
}

/**
 * @brief Queue a message to be sent to this client
 *
 * Queue a message to be sent to this client by ading it to
 * its internal outgoing message buffer.
 *
 * @param buffer String message to send
 */
void Client::queueSend(const std::string &buffer) {
    if (!buffer.empty())
        _bufferOut.push_back(buffer);
}

bool Client::hasPendingOut() const {
    return (!_bufferOut.empty());
}

/**
 * @brief Send a message to the client
 *
 * Send the oldest message that has been queued up with
 * Client::queueSend()
 * to the client. Automatically updates the internal outgoing message
 * buffer with the sent data, even if a message was only partially sent.
 * Updates Client::pollFd.revents accodringly after calling send().
 * 
 * @return Returns the number of bytes sent to the client
 * @retval -1 If ::send() failed
 * @retval -2 If if the client was not connected or not ready to send
 */
ssize_t Client::send() {
    if (_markedForDeath) {
        Logger::warn << "Cannot send to dead client " << *this << std::endl;
        return (0);
    }
    if (!_connected) {
        Logger::warn << "Cannot send to disconnected client " << *this << std::endl;
        return (-2);
    }

    ssize_t total = 0;
    while (!_bufferOut.empty()) {
        ssize_t size = rawSend(_bufferOut.front());
        if (size == -1)
            break;
        total += size;
        if (size == static_cast<ssize_t>(_bufferOut.front().size())) {
            _bufferOut.pop_front();
            continue;                          // keep draining the queue
        }
        _bufferOut.front() = _bufferOut.front().substr(size);
        break;                                  // partial write, stop for now
    }

    bool stillPending = !_bufferOut.empty();
    _hasEpollFlagChanged = (stillPending != _needsEpollOut);
    _needsEpollOut = stillPending;
    return (total);
}

/**
 * @brief Directly send data to the client
 *
 * Perform a single ::send() of the given data on the client's
 * socket. This is the only place where the actual sending
 * syscall happens. Clears the client's EPOLLOUT event flag
 * on error.
 *
 * @param data Data to send
 * @return Returns the number of bytes sent to the client
 * @retval -1 If ::send() failed
 */
ssize_t Client::rawSend(const std::string &data)
{
    ssize_t size = ::send(_socket, data.c_str(), data.size(), 0);
    if (size == -1 && !(errno == EAGAIN || errno == EWOULDBLOCK)) // if errno == EAGAIN/EWOULDBLOCK, operation would block socket, retry later
    {
        Logger::warn << "Error sending data to client " << *this << std::endl;
        _events = _events & ~EPOLLOUT;
        return (size);
    }

    Logger::debug << "Sent " << size << " bytes to " << *this << std::endl;
    return (size);
}

/**
 * @brief Send a message to the client immediately
 *
 * Send a message directly to the client, bypassing the outgoing
 * message buffer and the epoll writability checks of
 * @ref Client::send "send()". The socket is non-blocking, so
 * this is a best effort send that can not block.
 *
 * IMPORTANT: This jumps ahead of any messages still queued in
 * the client's outgoing buffer. Only use this for final messages
 * to a client that is about to be disconnected and will never
 * get another chance at being sent to, e.g. an ERROR line on QUIT.
 * For everything else use @ref Client::queueSend "queueSend()".
 *
 * @param data Message to send
 * @return Returns the number of bytes sent to the client
 * @retval -1 If ::send() failed or the client was not connected
 */
ssize_t Client::sendNow(const std::string &data)
{
    if (_markedForDeath || !_connected) {
        Logger::warn << "Cannot send to disconnected client " << *this << std::endl;
        return (-1);
    }
    return (rawSend(data));
}

/**
 * @brief Check if a client has received a complete message
 * 
 * Check if a client has a complete message at the beginning of its incoming
 * message buffer.
 *
 * @return The completeness of the first message in the incoming buffer
 * @retval true if the client has a complete message
 * @retval false if the client does not have a complete message 
 */
bool Client::hasCompleteIncoming() {
    if (_bufferIn.size() == 0)
        return (false);
    return (_bufferIn.front().find(Message::terminator) != std::string::npos);
}

/**
 * @brief Get the message received by the client
 *
 * Returns the oldest message in the client's received message buffer
 * and removes it from the internal buffer.
 *
 * @return The received message
 */
std::string Client::getIncoming() {
    if (_bufferIn.size() == 0)
        return ("");

    std::string msg = _bufferIn.front();
    _bufferIn.pop_front();
    return (msg);
}

/**
 * @brief Receive a message from the client
 *
 * Receive a message from the client if possible and add
 * it to the internal incoming message buffer.
 * Updates Client::pollFd.revents accodingly after calling recv().
 *
 * @return Returns the number of bytes received from the client
 * @retval -1 If the client had an error, including th client being
 * not being connected or not ready to receive.
 */
ssize_t Client::recv() {
    if (_markedForDeath) {
        Logger::warn << "Cannot recieve from dead client " << *this << std::endl;
        return (-1);
    }
    if (!_connected) {
        Logger::warn << "Cannot receive from disconnected client " << *this << std::endl;
        return (-1);
    }
    if (!canRecv()) {
        Logger::warn << "Client " << *this << " is not ready to receive" << std::endl;
        return (-1);
    }
    char buffer[CLIENT_RECVSIZE + 1];
    ssize_t amount = ::recv(_socket, buffer, CLIENT_RECVSIZE, 0);
    _events = _events & ~EPOLLIN;
    if (amount < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return (0);
        Logger::warn << "Error receiving data from client " << *this << std::endl;
        return (-1);
    }
    if (amount == 0)
        return (0);
    buffer[amount] = '\0';

    Logger::debug << "Received " << amount << " bytes from " << *this << ":\n";
    Logger::debug << "\t\"" << buffer << "\"" << std::endl;

    std::string sBuffer(buffer);
    std::deque<std::string> inputs;
    size_t start = 0;
    while (start < sBuffer.size() && start != std::string::npos) {
        size_t delim = sBuffer.find(Message::terminator, start);
        if (delim >= sBuffer.size() || delim == std::string::npos)
            inputs.push_back(sBuffer.substr(start, sBuffer.size() - start));
        else {
            delim += Message::terminator.size();
            inputs.push_back(sBuffer.substr(start, delim - start));
        }
        start = delim;
    }

    if (!inputs.empty() && !_bufferIn.empty() && _bufferIn.back().find(Message::terminator) == std::string::npos) {
        _bufferIn.back().append(inputs[0]);
        inputs.erase(inputs.begin());
    }

    _bufferIn.insert(_bufferIn.end(), inputs.begin(), inputs.end());
    return (amount);
}

/**
 * \brief check if `EPOLLOUT` is set.
 */

/**
 * @brief Check if a client can be received from
 * 
 * Check if a client can be reseived from by checking
 * the events stored in its pollFd.revents.
 *
 * @return The receive status of the client
 * @retval true if the client can be received from
 * @retval false if the client can not be received from 
 */
bool Client::canRecv() const {
    return (_events & EPOLLIN);
}

/**
 * @brief Check if a client had a poll error
 * 
 * Check if a client had an error during the last time
 * its socket was polled using the events stored in its
 * pollFd.revents.
 *
 * Currently the following errors are checked: POLLHUP, POLLERR.
 *
 * @return The error status of the client
 * @retval true if the client had an error
 * @retval false if the client did not have an error 
 */
/**
 * @brief Set the events of the client
 * 
 * Set the poll events of the client.
 * Only use this with values returned by
 * epoll() that you verified concern this
 * client.
 *
 * @param events event mask to set
 */
void Client::setEvents(uint32_t events) {
    _events = events;
}

/**
 * @brief Returns the client mask of the client
 * 
 * The client mask is a string formatted as
 * "nick!user@host" where nick is the client's nickname,
 * user is the client's username and host is the server's
 * hostname.
 *
 * @return The client mask
 */
std::string Client::mask() const {
    return (nick + "!" + user + "@" + NetworkHost::name);
}

void Client::markForDeath() {
    _markedForDeath = true;
}

bool Client::isMarkedForDeath() const {
    return _markedForDeath;
}


bool Client::needsEpollout() const {
    return (_needsEpollOut);
}

void Client::resetEpollFlagChanged() {
    _hasEpollFlagChanged = false;
}

bool Client::hasEpollFlagChanged() const {
    return _hasEpollFlagChanged;
}

/**
 * @brief Write a client's data to an ostream
 *
 * Writes a client's data to an ostream in the following format:
 * "Client<fd>[CRSE]" where "<fd>" is the client's socket's file descriptor.
 * The letters C, R, S and E stand for Connected, Receive, Send and Error,
 * representing the statusses returned by Client::isConnected(),
 * connection / recv-ready / write-ready / error event bits respectively.
 * If the status return is true the letter will be shown, if it is false a dash
 * ("-") will be printed instead.
 * 
 * @relates Client
 *
 * @param stream Stream to write into
 * @param client Client who to write into the stream
 * @return Reference to the updated stream.
 */
std::ostream &operator<<(std::ostream &stream, const Client &client) {
    stream << "Client" << client.getSocket();
	stream << "/" << client.nick;
	stream << "[";
    stream << (client.isConnected() ? "C" : "-");
    stream << (client.canRecv() ? "R" : "-");
    stream << ((client._events & EPOLLOUT) ? "S" : "-");
    stream << ((client._events & (EPOLLHUP | EPOLLERR)) ? "E" : "-");
    stream << "]";
    return (stream);
}

