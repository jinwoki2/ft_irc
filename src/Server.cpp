#include <arpa/inet.h>
#include <unistd.h>
#include <sys/socket.h>
#include <stdexcept>
#include <fcntl.h>
#include <netinet/in.h>
#include <cstring>
#include <cerrno>
#include <iostream>
#include <utility>
#include <signal.h>

#include "Server.hpp"
#include "IProtocol.hpp"

namespace
{
    volatile sig_atomic_t g_stopRequested = 0;

    void handleStopSignal(int) {
        g_stopRequested = 1;
    }

    bool installSignal(int signum, void (*handler)(int)) {
        struct sigaction sa;
        std::memset(&sa, 0, sizeof(sa));
        sa.sa_handler = handler;
        if (sigemptyset(&sa.sa_mask) == -1)
            return false;
        sa.sa_flags = 0;
        return sigaction(signum, &sa, NULL) == 0;
    }

    void setupSignals() {
        g_stopRequested = 0;
        if (!installSignal(SIGPIPE, SIG_IGN)
            || !installSignal(SIGINT, handleStopSignal)
            || !installSignal(SIGTERM, handleStopSignal)
            || !installSignal(SIGQUIT, handleStopSignal))
            throw std::runtime_error("Signal setup failed");
    }
}

Server::Server(int port, IProtocol& protocol)
    : _port(port), _listenFd(-1), _protocol(protocol), _pollFds(), _connections()
{
    //empty
}

Server::~Server() {
    for (std::map<int, Connection>::iterator it = _connections.begin(); it != _connections.end(); it++)
        ::close(it->first);

    if (_listenFd >= 0)
        ::close(_listenFd);
}

void Server::acceptConnection() {
    struct sockaddr_in clientAddr;
    socklen_t addrLen = sizeof(clientAddr);
    std::memset(&clientAddr, 0, sizeof(clientAddr));

    int clientFd = accept(_listenFd, reinterpret_cast<struct sockaddr *>(&clientAddr), &addrLen);

    if (clientFd == -1) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK || errno == ECONNABORTED)
            return;
        throw std::runtime_error("accept() failed");
    }

    if (fcntl(clientFd, F_SETFL, O_NONBLOCK) == -1) {
        ::close(clientFd);
        throw std::runtime_error("Client fcntl() failed");
    }

    const char* ip = inet_ntoa(clientAddr.sin_addr);
    std::string host = (ip != NULL && ip[0] != '\0') ? ip : "localhost";

    struct pollfd clientPoll;

    clientPoll.fd = clientFd;
    clientPoll.events = POLLIN;
    clientPoll.revents = 0;

    try {
        _pollFds.reserve(_pollFds.size() + 1);
        _connections.insert(std::make_pair(clientFd, Connection(clientFd, host)));
        _protocol.onConnect(clientFd, host);
        _pollFds.push_back(clientPoll);
    }
    catch (...) {
        _connections.erase(clientFd);
        try {
            _protocol.onDisconnect(clientFd);
        }
        catch (...) {
        }
        ::close(clientFd);
        throw;
    }

    std::cout << "Client connected: fd " << clientFd << std::endl;
}

bool Server::handleRead(int fd) {
    std::map<int, Connection>::iterator it = _connections.find(fd);

    if (it == _connections.end())
        throw std::logic_error("handleRead(): unknown client fd");

    Connection& conn = it->second;
    if (conn.isClosingAfterFlush())
        return true;

    // 42 subject rule: perform exactly one ::recv() per poll() POLLIN event.
    char buffer[4096];
    ssize_t received = ::recv(fd, buffer, sizeof(buffer), 0);

    if (received <= 0) {
        disconnectClient(fd);
        return false;
    }

    std::string& recvBuffer = conn.getRecvBuffer();
    recvBuffer.append(buffer, static_cast<std::size_t>(received));

    // Option A framing: accept both RFC `\r\n` and `nc` `\n`; discard >510-byte
    // payload lines safely until the next `\n` to prevent framing desync.
    while (true) {
        std::size_t nl = recvBuffer.find('\n');

        if (conn.isDiscardingLine()) {
            if (nl == std::string::npos) {
                recvBuffer.clear();
                break;
            }
            recvBuffer.erase(0, nl + 1);
            conn.setDiscardingLine(false);
            continue;
        }

        if (nl == std::string::npos) {
            if (recvBuffer.size() > 511) {
                recvBuffer.clear();
                conn.setDiscardingLine(true);
            }
            break;
        }

        std::size_t lineLen = (nl > 0 && recvBuffer[nl - 1] == '\r') ? nl - 1 : nl;
        if (lineLen > 510) {
            recvBuffer.erase(0, nl + 1);
            continue;
        }

        std::string line = recvBuffer.substr(0, lineLen);
        recvBuffer.erase(0, nl + 1);

        if (!line.empty()) {
            try {
                _protocol.onMessage(fd, line);
            }
            catch (const std::exception&) {
                disconnectClient(fd);
                return false;
            }
            if (conn.isClosingAfterFlush()) {
                recvBuffer.clear();
                return true;
            }
        }
    }

    return true;
}

bool Server::handleWrite(int fd) {
    std::map<int, Connection>::iterator it = _connections.find(fd);

    if (it == _connections.end())
        throw std::logic_error("handleWrite(): unknown client fd");

    std::string& sendBuffer = it->second.getSendBuffer();

    // 42 subject rule: perform at most one ::send() per poll() POLLOUT event.
    if (!sendBuffer.empty()) {
        ssize_t sent = ::send(fd, sendBuffer.data(), sendBuffer.size(), 0);

        if (sent <= 0) {
            disconnectClient(fd);
            return false;
        }
        sendBuffer.erase(0, static_cast<std::size_t>(sent));
    }

    if (!sendBuffer.empty())
        return true;

    for (std::size_t i = 1; i < _pollFds.size(); i++) {
        if (_pollFds[i].fd == fd) {
            _pollFds[i].events &= ~POLLOUT;
            break;
        }
    }

    if (it->second.isClosingAfterFlush()) {
        disconnectClient(fd);
        return false;
    }

    return true;
}

void Server::disconnectClient(int fd) {
    if (_connections.find(fd) == _connections.end())
        return ;

    // Notify protocol synchronously BEFORE ::close(fd) so OS fd reuse cannot leak state.
    try {
        _protocol.onDisconnect(fd);
    }
    catch (...) {
    }

    for (std::size_t i = 1; i < _pollFds.size(); ++i) {
        if (_pollFds[i].fd == fd) {
            _pollFds.erase(_pollFds.begin() + i);
            break;
        }
    }

    _connections.erase(fd);
    ::close(fd);

    std::cout << "Client disconnected: fd " << fd << std::endl;
}

void Server::run() {
    setupSignals();

    _listenFd = socket(AF_INET, SOCK_STREAM, 0);

    if (_listenFd == -1)
        throw std::runtime_error("socket() failed");

    int option = 1;

    if (setsockopt(_listenFd, SOL_SOCKET, SO_REUSEADDR, &option, sizeof(option)) == -1)
        throw std::runtime_error("setsockopt() failed");

    if (fcntl(_listenFd, F_SETFL, O_NONBLOCK) == -1) {
        throw std::runtime_error("Listening fcntl() failed");
    }

    struct  sockaddr_in address;
    std::memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(_port);

    if (bind(_listenFd, reinterpret_cast<struct sockaddr *>(&address), sizeof(address)) == -1)
        throw std::runtime_error("bind() failed");

    if (listen(_listenFd, SOMAXCONN) == -1)
        throw std::runtime_error("listen() failed");

    struct pollfd   listenPoll;

    listenPoll.fd = _listenFd;
    listenPoll.events = POLLIN;
    listenPoll.revents = 0;

    _pollFds.push_back(listenPoll);

    while (!g_stopRequested) {
        int ready = poll(&_pollFds[0], _pollFds.size(), -1);

        if (ready == -1) {
            if (errno == EINTR)
                continue;
            throw std::runtime_error("poll() failed");
        }

        for (std::size_t i = 0; i < _pollFds.size();) {
            int fd = _pollFds[i].fd;
            short revents = _pollFds[i].revents;

            if (fd == _listenFd) {
                if (revents & (POLLERR | POLLHUP | POLLNVAL))
                    throw std::runtime_error("Listening socket error");

                if (revents & POLLIN) {
                    try {
                        acceptConnection();
                    }
                    catch (const std::exception& e) {
                        std::cerr << "Accept error: " << e.what() << std::endl;
                    }
                }

                i++;
                continue;
            }

            if (revents & (POLLERR | POLLNVAL)) {
                disconnectClient(fd);
                continue;
            }
            else if (revents & POLLIN) {
                if (!handleRead(fd))
                    continue;
            }
            else if (revents & POLLOUT) {
                if (!handleWrite(fd))
                    continue;
            }
            else if (revents & POLLHUP) {
                disconnectClient(fd);
                continue;
            }

            ++i;
        }
    }
}

void Server::send(int fd, const std::string& data) {
    std::map<int, Connection>::iterator it = _connections.find(fd);

    if (it == _connections.end() || data.empty())
        return ;

    for (std::size_t i = 1; i < _pollFds.size(); i++) {
        if (_pollFds[i].fd == fd) {
            it->second.getSendBuffer().append(data);
            _pollFds[i].events |= POLLOUT;
            return;
        }
    }
}

void Server::close(int fd) {
    std::map<int, Connection>::iterator it = _connections.find(fd);

    if (it == _connections.end())
        return ;

    it->second.markClosingAfterFlush();
    for (std::size_t i = 1; i < _pollFds.size(); i++) {
        if (_pollFds[i].fd == fd) {
            _pollFds[i].events &= ~POLLIN;
            _pollFds[i].events |= POLLOUT;
            return;
        }
    }
}
