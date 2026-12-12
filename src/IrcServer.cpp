#include "IrcServer.hpp"

IrcServer::IrcServer(int port, const std::string &password)
    : _clock(), _protocol(password, _clock), _server(port, _protocol)
{
    _protocol.setSender(&_server);
}

IrcServer::~IrcServer()
{
    _protocol.setSender(NULL);
}

void	IrcServer::run()
{
    _server.run();
}
