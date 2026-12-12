#ifndef SERVER_HPP
#define SERVER_HPP

#include <poll.h>
#include <vector>
#include <map>
#include <string>

#include "Connection.hpp"
#include "ISender.hpp"

class   IProtocol;

class Server : public ISender
{
private:
    int                         _port;
    int                         _listenFd;
    IProtocol&                  _protocol;

    std::vector<struct pollfd>  _pollFds;
    std::map<int, Connection>   _connections;

    Server();
    Server(const Server& other);
    Server& operator=(const Server& other);

    void    acceptConnection();
    bool    handleRead(int fd);
    bool    handleWrite(int fd);
    void    disconnectClient(int fd);

public:
    Server(int port, IProtocol& protocol);
    virtual ~Server();

    void            run();
    virtual void    send(int fd, const std::string& data);
    virtual void    close(int fd);
};

#endif
