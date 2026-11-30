#include "ClientRegistry.hpp"
#include "Client.hpp"
#include "IrcCaseMapping.hpp"

ClientRegistry::ClientRegistry(void)
{
}

ClientRegistry::~ClientRegistry(void)
{
	for (std::map<int, Client*>::iterator it = this->_byFd.begin();
		 it != this->_byFd.end(); ++it)
	{
		delete it->second;
	}
	this->_byFd.clear();
	this->_fdByNormNick.clear();
}

Client&	ClientRegistry::create(int fd, const std::string& host)
{
	if (this->_byFd.find(fd) != this->_byFd.end())
		this->remove(fd);

	Client*	client = new Client(fd, host);
	this->_byFd[fd] = client;
	return (*client);
}

void	ClientRegistry::remove(int fd)
{
	std::map<int, Client*>::iterator	it = this->_byFd.find(fd);
	if (it == this->_byFd.end())
		return ;

	const std::string&	nick = it->second->getNickname();
	if (!nick.empty())
		this->_fdByNormNick.erase(IrcCaseMapping::normalize(nick));

	delete it->second;
	this->_byFd.erase(it);
}

Client*	ClientRegistry::findByFd(int fd) const
{
	std::map<int, Client*>::const_iterator	it = this->_byFd.find(fd);
	if (it == this->_byFd.end())
		return (NULL);
	return (it->second);
}

Client*	ClientRegistry::findByNick(const std::string& nick) const
{
	std::map<std::string, int>::const_iterator	it
		= this->_fdByNormNick.find(IrcCaseMapping::normalize(nick));
	if (it == this->_fdByNormNick.end())
		return (NULL);
	return (this->findByFd(it->second));
}

void	ClientRegistry::updateNick(Client& client, const std::string& newNick)
{
	const std::string&	oldNick = client.getNickname();
	if (!oldNick.empty())
		this->_fdByNormNick.erase(IrcCaseMapping::normalize(oldNick));

	client.setNickname(newNick);
	if (!newNick.empty())
		this->_fdByNormNick[IrcCaseMapping::normalize(newNick)] = client.getFd();
}

bool	ClientRegistry::isNickInUse(const std::string& nick) const
{
	return (this->_fdByNormNick.find(IrcCaseMapping::normalize(nick))
			!= this->_fdByNormNick.end());
}
