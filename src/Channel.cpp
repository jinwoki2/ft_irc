#include "Channel.hpp"
#include <utility>
#include "NumericCode.hpp"

/* ------------------------------------------------------------------------- */
//	formatSize
/* ------------------------------------------------------------------------- */

static std::string	formatSize(std::size_t value)
{
	if (value == 0)
		return ("0");

	std::string	digits;
	while (value > 0) {
		digits.push_back(static_cast<char>('0' + (value % 10)));
		value /= 10;
	}

	std::string	reversed;
	reversed.reserve(digits.size());
	for (std::string::reverse_iterator it = digits.rbegin();
		 it != digits.rend(); ++it)
	{
		reversed.push_back(*it);
	}
	return (reversed);
}

/* ------------------------------------------------------------------------- */
//	Channel
/* ------------------------------------------------------------------------- */

Channel::Channel(const std::string& name)
	: _name(name),
	  _topic(),
	  _topicSetter(),
	  _topicSetAt(0),
	  _key(),
	  _userLimit(0),
	  _inviteOnly(false),
	  _topicRestricted(false),
	  _members(),
	  _operators(),
	  _invited()
{
}

const std::string&	Channel::getName(void) const
{
	return (this->_name);
}

const std::string&	Channel::getTopic(void) const
{
	return (this->_topic);
}

const std::string&	Channel::getTopicSetter(void) const
{
	return (this->_topicSetter);
}

std::time_t	Channel::getTopicSetAt(void) const
{
	return (this->_topicSetAt);
}

bool	Channel::hasTopic(void) const
{
	return (!this->_topic.empty());
}

void	Channel::setTopic(const std::string& topic,
						  const std::string& setter,
						  std::time_t setAt)
{
	if (topic.empty()) {
		this->_topic.clear();
		this->_topicSetter.clear();
		this->_topicSetAt = 0;
		return ;
	}

	std::string	topicCopy(topic);
	std::string	setterCopy(setter);

	// Nothrow commit: swaps and scalar assignment cannot throw.
	this->_topic.swap(topicCopy);
	this->_topicSetter.swap(setterCopy);
	this->_topicSetAt = setAt;
}

bool	Channel::isInviteOnly(void) const
{
	return (this->_inviteOnly);
}

void	Channel::setInviteOnly(bool enabled)
{
	this->_inviteOnly = enabled;
}

bool	Channel::isTopicRestricted(void) const
{
	return (this->_topicRestricted);
}

void	Channel::setTopicRestricted(bool enabled)
{
	this->_topicRestricted = enabled;
}

bool	Channel::hasKey(void) const
{
	return (!this->_key.empty());
}

const std::string&	Channel::getKey(void) const
{
	return (this->_key);
}

void	Channel::setKey(const std::string& key)
{
	this->_key = key;
}

void	Channel::clearKey(void)
{
	this->_key.clear();
}

bool	Channel::hasUserLimit(void) const
{
	return (this->_userLimit > 0);
}

std::size_t	Channel::getUserLimit(void) const
{
	return (this->_userLimit);
}

void	Channel::setUserLimit(std::size_t limit)
{
	this->_userLimit = limit;
}

void	Channel::clearUserLimit(void)
{
	this->_userLimit = 0;
}

/**
 * RFC 2812 3.2.1 — Join eligibility check:
 * alreadyMember || (passInviteOnly && passKey && passUserLimit)
 */
bool	Channel::canJoin(int fd, const std::string& key, int& errCode) const
{
	if (this->isMember(fd)) {
		errCode = 0;
		return (true);
	}
	if (this->_inviteOnly && !this->isInvited(fd)) {
		errCode = ERR_INVITEONLYCHAN;
		return (false);
	}
	if (!this->_key.empty() && key != this->_key) {
		errCode = ERR_BADCHANNELKEY;
		return (false);
	}
	if (this->_userLimit > 0 && this->_members.size() >= this->_userLimit) {
		errCode = ERR_CHANNELISFULL;
		return (false);
	}
	errCode = 0;
	return (true);
}

void	Channel::addMember(int fd, bool asOp)
{
	std::pair<std::set<int>::iterator, bool>	inserted = this->_members.insert(fd);

	if (asOp) {
		try {
			this->_operators.insert(fd);
		}
		catch (...) {
			if (inserted.second)
				this->_members.erase(inserted.first);
			throw;
		}
	}
	this->_invited.erase(fd);
}

void	Channel::removeMember(int fd)
{
	this->_members.erase(fd);
	this->_operators.erase(fd);
}

bool	Channel::isMember(int fd) const
{
	return (this->_members.find(fd) != this->_members.end());
}

bool	Channel::isOperator(int fd) const
{
	return (this->_operators.find(fd) != this->_operators.end());
}

void	Channel::setOperator(int fd, bool enabled)
{
	if (enabled) {
		if (this->isMember(fd))
			this->_operators.insert(fd);
	}
	else {
		this->_operators.erase(fd);
	}
}

bool	Channel::isInvited(int fd) const
{
	return (this->_invited.find(fd) != this->_invited.end());
}

void	Channel::invite(int fd)
{
	this->_invited.insert(fd);
}

void	Channel::removeInvite(int fd)
{
	this->_invited.erase(fd);
}

bool	Channel::empty(void) const
{
	return (this->_members.empty());
}

std::size_t	Channel::memberCount(void) const
{
	return (this->_members.size());
}

const std::set<int>&	Channel::getMembers(void) const
{
	return (this->_members);
}

std::string	Channel::getModeString(bool showSecrets) const
{
	std::string	flags("+");
	std::string	params;

	if (this->_inviteOnly)
		flags += 'i';
	if (this->_topicRestricted)
		flags += 't';
	if (!this->_key.empty()) {
		flags += 'k';
		params += ' ';
		params += showSecrets ? this->_key : "*";
	}
	if (this->_userLimit > 0) {
		flags += 'l';
		params += ' ';
		params += formatSize(this->_userLimit);
	}
	return (flags + params);
}
