#ifndef CLIENT_HPP
/**
 * @brief Include guard
 * 
 * Include guard to prevent including the header multiple times.
 * The preprocessor will not care and paste the file 17 times
 * anyways but at least the compiler will only see a single
 * definition of each element of the header.
 */
# define CLIENT_HPP

/**
 * @defgroup Clients Clients
 * @ingroup Networking
 * @brief Client connections
 *
 * A client, sometimes also referred to as a user, is a person
 * that is connected to the server. Clients can send and receive
 * messages to and from the server. For infirmation on how to
 * connect a client see @ref Client "the client class".
 * 
 * Currently you cannot create an IRC connection as the required
 * tools and utilities have not yet been implemented.
 */

#include <sys/epoll.h>
#include <deque>
#include <string>
#include <sys/socket.h>
#include <stdint.h>


/**
 * @brief Amount of bytes received at once
 *
 * The amount of bytes that are attempted to be read
 * at once when calling @ref Client::recv "recv()". 
 */
#define CLIENT_RECVSIZE 512

/**
 * @brief Connected IRC client (socket + I/O buffers + registration state).
 *
 * NetworkHost owns epoll readiness and outbound queueing via enqueueSend.
 * Incoming complete lines are drained with recv/hasCompleteIncoming/getIncoming.
 *
 * @ingroup Clients
 */

class Client {
    private:
        bool _connected;
        bool _markedForDeath;
        bool _needsEpollOut;
        bool _hasEpollFlagChanged;

        std::deque<std::string> _bufferOut;
        std::deque<std::string> _bufferIn;
        int _socket;
        uint32_t _events;

        Client(const Client &);
        Client &operator=(const Client &);

        void queueSend(const std::string &buffer);
        ssize_t rawSend(const std::string &data);
        bool hasPendingOut() const;

        friend class NetworkHost;
        friend std::ostream &operator<<(std::ostream &stream, const Client &client);
    public:
        sockaddr addr;
        socklen_t addrlen;

        std::string nick;
        std::string user;
        std::string realname;

        bool registered;
        bool passReceived;
        bool nickReceived;
        bool userReceived;

        Client();
        ~Client();

        void connect(int socketFd);
        void disconnect();
        bool isConnected() const;
        int getSocket() const;


        ssize_t send();
        ssize_t sendNow(const std::string &data);

        bool hasCompleteIncoming();
        std::string getIncoming();
        ssize_t recv();

        bool canRecv() const;
        void setEvents(uint32_t events);

        std::string mask() const;

        void markForDeath();
        bool isMarkedForDeath() const;

        bool needsEpollout() const;
        void resetEpollFlagChanged();
        bool hasEpollFlagChanged() const;
};

std::ostream &operator<<(std::ostream &stream, const Client &client);

#endif //CLIENT_HPP
