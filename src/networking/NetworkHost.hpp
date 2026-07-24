#ifndef NETWORK_HOST_HPP
/**
 * @brief Include guard
 * 
 * Include guard to prevent including the header multiple times.
 * The preprocessor will not care and paste the file 17 times
 * anyways but at least the compiler will only see a single
 * definition of each element of the header.
 */
# define NETWORK_HOST_HPP

#include "Channel.hpp"
#include "../core/CommandDispatcher.hpp"
#include <netinet/in.h>
#include <map>
#include <list>

class Event;

/**
 * @defgroup Networking Networking
 * @brief Networking utilities
 * 
 * The tools required for networking and I/O operations.
 *
 * The main part of the networking utilities is the
 * @ref NetworkHost "network host". The network host handles
 * connecting, disconnecting and managing clients stored in its
 * internal list. The I/O status of all connected clients can be
 * verified using @ref NetworkHost::poll "poll()", which polls
 * their sockets for I/O readiness.
 *
 * Individual connections and oparations are managed through the
 * @ref Client "client" class. Clients wrap around a socket
 * to send/receive data to/from it, automatically handling
 * the sending and reception of partial data.
 */

/**
 * @brief TCP protocol ID
 * 
 * A macro for the TCP protocol ID to avoid magic numbers.
 * 
 * @ingroup Networking
 */
#define PROTO_TCP 6

#define MAX_POLLEVENTS 64

/**
 * @brief A network host class to handle direct network communication.
 * 
 * The network host class initialises and contains all tools and data
 * required to send, receive and broadcast messages to clients.
 * Uses an internal list of @ref Client "clients" for all I/O operations.
 *
 * Once opened with @ref NetworkHost::open "open()", the host will open a socket
 * on a given port (or its @ref NetworkHost::defaultPort "default port") and listen
 * for incoming connections. This socket is also referred to as "server socket". To
 * check for incoming connections, use the poll method, followed by
 * @ref NetworkHost::updateClients "updateClients()" to automatically accept new clients.
 * If you are sure that you have no clients currently connected, you can also use
 * @ref NetworkHost::checkIncoming "checkIncoming()" but it is not advised to do so.
 *
 * Once one or more clients have connected, you simply need to regularly call
 * @ref NetworkHost::poll "poll()" followed by
 * @ref NetworkHost::updateClients "updateClients()" and the host will automatically
 * receive and redistribute messages from and to clients.
 *
 * To perform I/O availability checks the network host uses the epoll API.
 * For more information on epoll see `man epoll`.
 *
 * @ingroup Networking
 */
class NetworkHost {
    private:
        bool _isOpen;

        sockaddr_in _addr;
        int _serverSocket;

        int _epollFd;
        uint32_t _epollEvents;

        std::list<Channel *> _channels;
        std::map<int, Client*> _plebs;

        void setWriteInterest(int fd, bool enable);
        void setWriteInterest(Client *client, bool enable);

        void recvClients();
        void sendClients();
        void checkIncoming();
        void removeClient(int fd);
        void addClient(Client *newClient);

        // Non-copyable: owns sockets / epoll / heap clients.
        NetworkHost(const NetworkHost &other);
        NetworkHost &operator=(const NetworkHost &other);

    public:
        const static unsigned short defaultPort;
        const static std::string name;
        static short pollTimeout;

        NetworkHost();
        ~NetworkHost();


        void setPort(int port);
        void setPassword(std::string &password);

        void open();
        bool isOpen();
        void close();
        int poll();

        Client *getClient(const std::string &nick);

        // Queue bytes and arm EPOLLOUT when needed.
        void enqueueSend(Client *client, const std::string &data);

        void updateClients();

        void addChannel(Channel *channel);
        const std::list<Channel*> &getChannels() const;
        Channel *getChannel(const std::string &name);
        void rmChannel(Channel *channel);
};


extern NetworkHost g_host;

#endif //NETWORK_HOST_HPP