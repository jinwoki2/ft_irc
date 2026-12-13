#include "Client.hpp"

Client::Client(int fd, const std::string& host)
	: _fd(fd),
	  _host(host),
	  _passAccepted(false),
	  _hasNick(false),
	  _hasUser(false),
	  _capNegotiating(false),
	  _registered(false),
	  _invisible(false)
{
}

int	Client::getFd(void) const
{
	return (this->_fd);
}

const std::string&	Client::getHost(void) const
{
	return (this->_host);
}

const std::string&	Client::getNickname(void) const
{
	return (this->_nickname);
}

const std::string&	Client::getUsername(void) const
{
	return (this->_username);
}

const std::string&	Client::getRealname(void) const
{
	return (this->_realname);
}

std::string	Client::getPrefix(void) const
{
	return (this->_nickname + "!" + this->_username + "@" + this->_host);
}

bool	Client::isRegistered(void) const
{
	return (this->_registered);
}

bool	Client::isCapNegotiating(void) const
{
	return (this->_capNegotiating);
}

bool	Client::isInvisible(void) const
{
	return (this->_invisible);
}

void	Client::setCapNegotiating(bool active)
{
	this->_capNegotiating = active;
}

void	Client::setInvisible(bool invisible)
{
	this->_invisible = invisible;
}

void	Client::acceptPassword(void)
{
	this->_passAccepted = true;
}

void	Client::setNickname(const std::string& nick)
{
	if (nick.empty())
		return ;
	this->_nickname = nick;
	this->_hasNick = true;
}

void	Client::swapNickname(std::string& nick)
{
	if (nick.empty())
		return ;
	this->_nickname.swap(nick);
	this->_hasNick = true;
}

void	Client::setUserInfo(const std::string& user, const std::string& realname)
{
	std::string	newUser(user);
	std::string	newRealname(realname);

	this->_username.swap(newUser);
	this->_realname.swap(newRealname);
	this->_hasUser = true;
}

bool	Client::tryCompleteRegistration(void)
{
	if (this->_registered || this->_capNegotiating)
		return (false);
	if (!this->_passAccepted || !this->_hasNick || !this->_hasUser)
		return (false);
	this->_registered = true;
	return (true);
}
