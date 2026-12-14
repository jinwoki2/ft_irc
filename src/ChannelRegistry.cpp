#include "ChannelRegistry.hpp"
#include <utility>
#include "Channel.hpp"
#include "Client.hpp"
#include "IrcCaseMapping.hpp"

ChannelRegistry::ChannelRegistry(void)
	: _byNormName()
{
}

ChannelRegistry::~ChannelRegistry(void)
{
	for (std::map<std::string, Channel*>::iterator it = this->_byNormName.begin();
		 it != this->_byNormName.end(); ++it)
	{
		delete it->second;
	}
	this->_byNormName.clear();
}

Channel*	ChannelRegistry::find(const std::string& name) const
{
	std::map<std::string, Channel*>::const_iterator	it
		= this->_byNormName.find(IrcCaseMapping::normalize(name));
	if (it == this->_byNormName.end())
		return (NULL);
	return (it->second);
}

Channel&	ChannelRegistry::getOrCreate(const std::string& name,
										 const Client& creator,
										 bool& created)
{
	created = false;
	std::string									norm = IrcCaseMapping::normalize(name);
	std::map<std::string, Channel*>::iterator	it = this->_byNormName.find(norm);
	if (it != this->_byNormName.end())
		return (*it->second);

	Channel*	chan = new Channel(name);
	try {
		chan->addMember(creator.getFd(), true);
		this->_byNormName.insert(std::make_pair(norm, chan));
	}
	catch (...) {
		delete chan;
		throw;
	}
	created = true;
	return (*chan);
}

void	ChannelRegistry::removeIfEmpty(const std::string& name)
{
	std::map<std::string, Channel*>::iterator	it
		= this->_byNormName.find(IrcCaseMapping::normalize(name));
	if (it == this->_byNormName.end() || !it->second->empty())
		return ;

	delete it->second;
	this->_byNormName.erase(it);
}

std::vector<Channel*>	ChannelRegistry::getAllChannels(void) const
{
	std::vector<Channel*>	result;

	result.reserve(this->_byNormName.size());
	for (std::map<std::string, Channel*>::const_iterator it = this->_byNormName.begin();
		 it != this->_byNormName.end(); ++it)
	{
		result.push_back(it->second);
	}
	return (result);
}

std::vector<Channel*>	ChannelRegistry::getChannelsOf(int fd) const
{
	std::vector<Channel*>	result;

	for (std::map<std::string, Channel*>::const_iterator it = this->_byNormName.begin();
		 it != this->_byNormName.end(); ++it)
	{
		if (it->second->isMember(fd))
			result.push_back(it->second);
	}
	return (result);
}

// Zero-allocation (nothrow) cleanup for disconnect/QUIT paths so OOM can never
// leave stale memberships, operator privileges, pending invites, or empty channels.
void	ChannelRegistry::purgeClient(int fd)
{
	for (std::map<std::string, Channel*>::iterator it = this->_byNormName.begin();
		 it != this->_byNormName.end(); )
	{
		std::map<std::string, Channel*>::iterator	cur = it++;
		cur->second->removeInvite(fd);
		cur->second->removeMember(fd);
		if (cur->second->empty()) {
			delete cur->second;
			this->_byNormName.erase(cur);
		}
	}
}

std::vector<std::string>	ChannelRegistry::removeClientFromAll(int fd)
{
	std::vector<std::string>	removed;

	for (std::map<std::string, Channel*>::const_iterator it = this->_byNormName.begin();
		 it != this->_byNormName.end(); ++it)
	{
		if (it->second->isMember(fd))
			removed.push_back(it->second->getName());
	}

	this->purgeClient(fd);
	return (removed);
}
