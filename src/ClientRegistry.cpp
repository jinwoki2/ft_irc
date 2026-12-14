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
	try {
		this->_byFd[fd] = client;
	}
	catch (...)	{
		delete client;
		throw;
	}
	return (*client);
}

void	ClientRegistry::remove(int fd)
{
	std::map<int, Client*>::iterator	it = this->_byFd.find(fd);
	if (it == this->_byFd.end())
		return ;

	// Erase nickname index by fd scan (zero allocations / nothrow under OOM).
	for (std::map<std::string, int>::iterator nickIt = this->_fdByNormNick.begin();
		 nickIt != this->_fdByNormNick.end(); )
	{
		std::map<std::string, int>::iterator	cur = nickIt++;
		if (cur->second == fd) {
			this->_fdByNormNick.erase(cur);
			break;
		}
	}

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
	if (newNick.empty())
		return ;

	const std::string&	oldNick = client.getNickname();
	std::string			oldNorm = oldNick.empty() ? "" : IrcCaseMapping::normalize(oldNick);
	std::string			newNorm = IrcCaseMapping::normalize(newNick);
	std::string			nickCopy(newNick);

	std::map<std::string, int>::iterator	oldIt = this->_fdByNormNick.end();
	if (!oldNorm.empty() && oldNorm != newNorm)
		oldIt = this->_fdByNormNick.find(oldNorm);

	if (oldNorm != newNorm)
		this->_fdByNormNick[newNorm] = client.getFd();

	// Nothrow commit: swap and iterator-erase never throw.
	client.swapNickname(nickCopy);
	if (oldIt != this->_fdByNormNick.end())
		this->_fdByNormNick.erase(oldIt);
}

bool	ClientRegistry::isNickInUse(const std::string& nick) const
{
	return (this->_fdByNormNick.find(IrcCaseMapping::normalize(nick))
			!= this->_fdByNormNick.end());
}
