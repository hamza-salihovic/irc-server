#include "NetworkHost.hpp"
#include "../util/Logger.hpp"
#include "../util/IrcCase.hpp"


#include "Client.hpp"

#include <fcntl.h>
#include <iterator>
#include <sys/epoll.h>
#include <unistd.h>
#include <netinet/tcp.h>
#include <cerrno>



/**
 * @brief Global network host
 * 
 * Global network host used by all modules.
 */
NetworkHost g_host;

/**
 * @brief The default port of the network host
 * 
 * This value is the default port that the network host
 * will use if no port is specified upon creation.
 *
 */
const unsigned short NetworkHost::defaultPort = 65505;

/**
 * @brief The host's name
 * 
 * This value is the hostname used by the server.
 * It is most important for client masks.
 */
const std::string NetworkHost::name = "ft_irc.42";

/**
 * @brief The timout of the host's polling attempts
 *
 * Specifies the timeout that @ref NetworkHost::poll "poll()"
 * uses when polling the host's server socket and clients.
 * The time is given in milliseconds. For further information
 * on this consult the man page of the epoll API.
 */
short NetworkHost::pollTimeout = 1000;

/**
 * @brief Construct a new NetworkHost object
 * 
 * Instantiat a new NetworkHost object with default values.
 * The address will be set to AF_INET(IPv4) and use the
 * default port, the server pollfd as well as the socket
 * will be set to -1 and the passwort is left blank.
 * Naturally, the host will be closed when instantiated
 * this way.
 *
 * @ref NetworkHost::defaultPort
 */
NetworkHost::NetworkHost() :
_isOpen(false), _serverSocket(-1), _epollFd(-1), _epollEvents(0) {
    _addr.sin_family = AF_INET;
    _addr.sin_port = htons(NetworkHost::defaultPort);
    _addr.sin_addr.s_addr = INADDR_ANY;

}

/**
 * @brief Destroy the NetworkHost object
 *
 * Destroy a NetworkHost object, closing it if needed.
 */
NetworkHost::~NetworkHost() {
    if (_isOpen) {
        close();
    }
}

/**
 * @brief Set the port of the NetworkHost
 * 
 * Sets the port of the host's address through htons().
 * This can only be done on a closed host and fails
 * silently if the host is open.
 *
 * For a list of possible ports consult iana.org.
 *
 * @param port Port the host should use.
 */
void NetworkHost::setPort(int port) {
    if (!_isOpen)
        _addr.sin_port = htons(port);
}

/**
 * @brief Set the password of the NetworkHost
 *
 * Sets the password the host requires for clients
 * to connect. This can only be done on a closed host
 * and fails silently if the host is open.
 *
 * @param password String password to use
 */
void NetworkHost::setPassword(std::string &password) {
    // Auth uses CommandDispatcher::_serverPassword; host keeps the hook for API parity.
    (void)password;
}

/**
 * @brief Open the NetworkHost
 * 
 * Opens the host for incoming connections.
 * If opening the socket, binding the socket,
 * creating the epoll process or setting the socket
 * to listen fails this function will fail silently.
 * Always check with @ref Host::isOpen "isOpen()" that
 * the host was opened correctly.
 */
namespace {
void closeFd(int &fd) {
    if (fd >= 0) {
        ::close(fd);
        fd = -1;
    }
}
} // namespace

void NetworkHost::open() {
    if (isOpen()) {
        Logger::warn << "Cannot open already open host" << std::endl;
        return;
    }

    Logger::info << "Creating epoll process..." << std::endl;
    _epollFd = epoll_create1(0);
    if (_epollFd == -1) {
        Logger::error << "Error creating epoll process!" << std::endl;
        return;
    }

    Logger::info << "Opening host..." << std::endl;
    _serverSocket = socket(AF_INET, SOCK_STREAM, PROTO_TCP);
    if (_serverSocket == -1) {
        Logger::error << "Unable to create server socket!" << std::endl;
        closeFd(_epollFd);
        return;
    }

    int flags = fcntl(_serverSocket, F_GETFL, 0);
    if (flags == -1 || fcntl(_serverSocket, F_SETFL, flags | O_NONBLOCK) == -1) {
        Logger::error << "Error setting server socket flags!" << std::endl;
        closeFd(_serverSocket);
        closeFd(_epollFd);
        return;
    }

    int opt = 1;
    if (setsockopt(_serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) != 0
        || bind(_serverSocket, (struct sockaddr*)&_addr, sizeof(_addr)) != 0
        || listen(_serverSocket, 16) != 0) {
        Logger::error << "Failed to prepare server socket!" << std::endl;
        closeFd(_serverSocket);
        closeFd(_epollFd);
        return;
    }

    Logger::info << "Registering server socket in epoll..." << std::endl;
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = _serverSocket;
    if (epoll_ctl(_epollFd, EPOLL_CTL_ADD, _serverSocket, &ev) == -1) {
        Logger::error << "Failed to register server socket in epoll!" << std::endl;
        closeFd(_serverSocket);
        closeFd(_epollFd);
        return;
    }

    _isOpen = true;
    Logger::info << "Successfully opened host" << std::endl;
}

/**
 * @brief Check if the host is open.
 *
 * Return the host's open status.
 *
 * @return The current status of the host
 * @retval true if the host is open
 * @retval false if the host is closed
 */
bool NetworkHost::isOpen() {
    return (_isOpen);
}

/**
 * @brief Close the NetworkHost
 *
 * Close all connections of the host by calling
 * Client::disconnect() followed by closing the
 * host itself.
 */
void NetworkHost::close() {
    if (!isOpen()) {
        Logger::warn << "Cannot close already closed host" << std::endl;
        return;
    }
    Logger::info << "Closing host..." << std::endl;

    std::map<int, Client*>::iterator iter = _plebs.begin();
    while (iter != _plebs.end()) {
        int fd = iter->first;
        Logger::info << "Disconnecting Client[" << fd << "]" << std::endl;
        try {
            _plebs[fd]->disconnect();
        }
        catch (std::exception &e) {
            Logger::error << "Error disconnecting client " << fd << " -> " << e.what() << std::endl;
        }
        delete _plebs[fd];
        ++iter;
    }
    _plebs.clear();
    
    for (std::list<Channel*>::iterator iter = _channels.begin(); iter != _channels.end(); ++iter) {
        delete *iter;
    }
    _channels.clear();

    ::close(_serverSocket);
    _serverSocket = -1;
    ::close(_epollFd);
    _epollFd = -1;
    _isOpen = false;
    Logger::info << "Successfully closed host" << std::endl;
}

/**
 * @brief Poll the host and connected clients
 *
 * Poll the host's socket for incoming connections
 * and all connected clients for I/O availability.
 *
 * For more detailed information on the return value
 * see `man poll`.
 *
 * @return The number of events detected
 * @retval -1 If the host was not open or epoll failed.
 */
int NetworkHost::poll() {
    if (!isOpen()) {
        return (-1);
    }

    struct epoll_event events[MAX_POLLEVENTS] = {};
    int pollRet = epoll_wait(_epollFd, events, MAX_POLLEVENTS, NetworkHost::pollTimeout);

    if (pollRet < 0) {
        if (errno == EINTR)
            return (0);
        return (-1);
    }
    if (pollRet == 0)
        return (pollRet);

    for (ssize_t i = 0; i < pollRet && i < MAX_POLLEVENTS; ++i) {
        int fd = events[i].data.fd;

        if (fd == _serverSocket) {
            _epollEvents = events[i].events;
            continue;
        }

        if (_plebs.find(fd) == _plebs.end()) {
            Logger::warn << "Error setting events of client " << fd << std::endl;
            continue;
        }
        _plebs[fd]->setEvents(events[i].events);
    }
    return (pollRet);
}


void NetworkHost::setWriteInterest(int fd, bool enable) {
    if (_epollFd == -1 || fd < 0)
        return;
    struct epoll_event ev;
    ev.events = EPOLLIN | (enable ? static_cast<uint32_t>(EPOLLOUT) : 0u);
    ev.data.fd = fd;
    if (epoll_ctl(_epollFd, EPOLL_CTL_MOD, fd, &ev) == -1) {
        Logger::warn << "Error updating write interest for fd " << fd << std::endl;
    }
}

void NetworkHost::setWriteInterest(Client *client, bool enable) {
    if (!client || !client->isConnected() || client->isMarkedForDeath())
        return;
    setWriteInterest(client->getSocket(), enable);
}

void NetworkHost::enqueueSend(Client *client, const std::string &data) {
    if (!client || client->isMarkedForDeath() || data.empty()) {
        if (!client)
            Logger::warn << "enqueueSend called with NULL client" << std::endl;
        return;
    }
    client->queueSend(data);
    if (client->hasPendingOut())
        setWriteInterest(client, true);
}


/**
 * @brief Add a client to the host
 *
 * Adds a client to the host's internal list of clients.
 *
 * @param newClient Client to add
 */
void NetworkHost::addClient(Client *newClient) {
    std::map<int, Client*>::iterator existing = _plebs.find(newClient->getSocket());
    if (existing != _plebs.end()) {
        Logger::warn << "Overwriting stale client on fd " << newClient->getSocket() << std::endl;
        delete existing->second;
        existing->second = newClient;
    }
    else
	    _plebs[newClient->getSocket()] = newClient;
    Logger::info << "Added client " << *newClient << std::endl;
}

/**
 * @brief Remove a client from the host
 *
 * Removes a client from the host's internal list of clients.
 * 
 * IMPORTANT: Also frees the client using delete!
 * 
 * @param fd Socket of the client
 */
void NetworkHost::removeClient(int fd) {
    std::map<int, Client*>::iterator it = _plebs.find(fd);
    if (it == _plebs.end()) {
        Logger::warn << "Could not find client at socket " << fd << " to remove" << std::endl;
        return;
    }
    Client *client = it->second;
    if (epoll_ctl(_epollFd, EPOLL_CTL_DEL, client->getSocket(), NULL)) {
        //Logger::warn << "Error removing client " << *client << " from epoll" << std::endl;
    }
    _plebs.erase(it);
    delete client;
    Logger::info << "Removed client at socket " << fd << std::endl;
}


Client *NetworkHost::getClient(const std::string &nick) {
    const std::string key = ircToLower(nick);
    for (std::map<int, Client*>::const_iterator it = _plebs.begin(); it != _plebs.end(); ++it) {
        Client *client = it->second;
        if (client && !client->isMarkedForDeath() && ircToLower(client->nick) == key)
            return (client);
    }
    return (NULL);
}


void NetworkHost::recvClients() {
    for (std::map<int, Client*>::iterator iter = _plebs.begin(); iter != _plebs.end(); ++iter) {
        Client *client = iter->second;
        if (!client || client->isMarkedForDeath())
            continue;
        // HUP/ERR with no readable data → drop. If EPOLLIN is set, drain first.
        if (client->hasError() && !client->canRecv()) {
            Logger::info << "Disconnecting " << *client << " (epoll error/hangup)" << std::endl;
            handleClientLeave(client);
            continue;
        }
        if (!client->canRecv())
            continue;

        Logger::debug << "Receiving from client " << *client << std::endl;
        int recvAmount = client->recv();
        if (recvAmount == 0) {
            Logger::debug << "Peer closed connection on " << *client << std::endl;
            Logger::info << "Disconnecting " << *client << std::endl;
            handleClientLeave(client);
            continue;
        }
        if (recvAmount == -2)
            continue; // not ready / EAGAIN
        if (recvAmount < 0) {
            Logger::warn << "Recv error on client " << *client << std::endl;
            handleClientLeave(client);
            continue;
        }

        while (client->hasCompleteIncoming()) {
            std::string incoming = client->getIncoming();
            Logger::info << "" << *client << " > " << incoming << std::endl;
            handleClientRecv(client, incoming);
        }
    }
}

/**
 * @brief Send to all available clients.
 *
 * Flush pending outbound queues. Sockets are nonblocking; EAGAIN
 * leaves data queued and EPOLLOUT armed for the next writable wake.
 */
void NetworkHost::sendClients() {
    for (std::map<int, Client*>::iterator iter = _plebs.begin(); iter != _plebs.end(); ++iter) {
        Client *client = iter->second;
        if (!client || client->isMarkedForDeath() || !client->hasPendingOut())
            continue;
        if (client->hasError()) {
            Logger::info << "Disconnecting " << *client << " (epoll error/hangup)" << std::endl;
            handleClientLeave(client);
            continue;
        }

        ssize_t amount = client->send();
        if (amount < 0) {
            Logger::warn << "Write error on " << *client << ", disconnecting..." << std::endl;
            handleClientLeave(client);
            continue;
        }
        setWriteInterest(client, client->hasPendingOut());
    }
}

/**
 * @brief Check if a client is waiting to connect and accept it
 *
 * Check the server socket for incoming connections and accept
 * the first one, connecting them with Client::connect() and
 * adding them to the internal client list.
 */
void NetworkHost::checkIncoming() {
    if (!(_epollEvents & EPOLLIN))
        return;
    _epollEvents = _epollEvents & ~EPOLLIN;

    while (true) {
        Client *newClient = new Client();
        int fd = accept(_serverSocket, &newClient->addr, &newClient->addrlen);
        if (fd < 0) {
            delete newClient;
            if (errno != EAGAIN && errno != EWOULDBLOCK)
                Logger::warn << "Error accepting new client" << std::endl;
            break;
        }
        if (fcntl(fd, F_SETFL, O_NONBLOCK)) {
            ::close(fd);
            delete newClient;
            Logger::warn << "Error setting client socket flags!" << std::endl;
            continue;
        }
        int nodelay = 1;
        if (setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay))) {
            Logger::warn << "Error setting TCP_NODELAY on fd " << fd << std::endl;
        }
        newClient->connect(fd);
        if (!newClient->isConnected()) {
            delete newClient;
            Logger::warn << "Error connecting new client!" << std::endl;
            continue;
        }
        struct epoll_event ev;
        ev.events = EPOLLIN;
        ev.data.fd = newClient->getSocket();
        if (epoll_ctl(_epollFd, EPOLL_CTL_ADD, ev.data.fd, &ev)) {
            Logger::warn << "Error adding client " << newClient << " to epoll!" << std::endl;
            try { newClient->disconnect(); } catch (std::exception &ignored) { (void)ignored; }
            delete newClient;
            continue;
        }
        addClient(newClient);
        Logger::info << "New client connected: " << *newClient << std::endl;
    }
}

/**
 * @brief Update all clients
 *
 * Update all clients by accepting
 * incoming connections with NetworkHost::checkIncoming(),
 * receiving from clients with NetworkHost::recvClients()
 * and sending to clients with NetworkHost::sendClients().
 */
void NetworkHost::updateClients() {
    checkIncoming();
    recvClients();
    sendClients();

    for (std::map<int, Client*>::iterator iter = _plebs.begin(); iter != _plebs.end(); ) {
        if (iter->second && iter->second->isMarkedForDeath()) {
            int fd = iter->first;
            ++iter;
            removeClient(fd);
        } else {
            ++iter;
        }
    }
}

/**
 * @brief Create a channel
 *
 * Add a channel to the host.
 * 
 * @param channel Channel to add
 */
void NetworkHost::addChannel(Channel *channel) {
    _channels.push_back(channel);
    Logger::info << "Added channel " << channel->getName() << std::endl;
}

/**
 * @brief Get the list of channels
 * 
 * Get the list of channels registered in the host.
 *
 * @return The channel list
 */
const std::list<Channel*> &NetworkHost::getChannels() const {
    return (_channels);
}

/**
 * @brief Get a channel from the host
 *
 * Get a channel from the host if it exists.
 * If the channel does not exist, this returns
 * NULL.
 * 
 * @param name Name of the channel to get 
 * @return A pointer to the requested channel
 * @retval NULL In case of errors, NULL is returned.
 */
Channel *NetworkHost::getChannel(const std::string &name) {
    std::list<Channel*>::iterator iter = _channels.begin();
    while (iter != _channels.end()) {
        Channel *channel = *iter;
        if (channel->getName() == name)
            return (channel);
        ++iter;
    }
    return (NULL);
}

/**

 * @brief Remove a channel from the host.
 * 
 * Remove a channel from the host if it
 * exists. If the channel does not exist,
 * this will fail silently.
 *
 * @param channel Channel to remove
 */
void NetworkHost::rmChannel(Channel *channel) {
    if (!channel)
        return;
    for (std::list<Channel*>::iterator iter = _channels.begin(); iter != _channels.end(); ++iter) {
        if (*iter == channel) {
            _channels.erase(iter);
            delete channel;
            return;
        }
		std::advance(iter, 1);
    }
    Logger::warn << "Could not find channel \"" << channel->getName() << "\" to delete" << std::endl;
}
