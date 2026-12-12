#ifndef IRCSERVER_HPP
#define IRCSERVER_HPP

#include <string>

#include "IrcProtocol.hpp"
#include "Server.hpp"
#include "SystemClock.hpp"

class IrcServer
{
private:
	SystemClock	_clock;
	IrcProtocol	_protocol;
	Server		_server;

	IrcServer();
	IrcServer(const IrcServer &other);
	IrcServer &operator=(const IrcServer &other);
public:
	IrcServer(int port, const std::string &password);
	~IrcServer();

	void	run();
};

#endif
