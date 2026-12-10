#ifndef CHANNEL_HPP
# define CHANNEL_HPP

# include <cstddef>
# include <ctime>
# include <set>
# include <string>

class Channel
{
private:
	std::string		_name;
	std::string		_topic;
	std::string		_topicSetter;
	std::time_t		_topicSetAt;
	std::string		_key;
	std::size_t		_userLimit;
	bool			_inviteOnly;
	bool			_topicRestricted;
	std::set<int>	_members;
	std::set<int>	_operators;
	std::set<int>	_invited;

public:
	explicit Channel(const std::string& name);

	const std::string&		getName(void) const;
	const std::string&		getTopic(void) const;
	const std::string&		getTopicSetter(void) const;
	std::time_t				getTopicSetAt(void) const;
	bool					hasTopic(void) const;
	void					setTopic(const std::string& topic,
									 const std::string& setter,
									 std::time_t setAt);

	bool					isInviteOnly(void) const;
	void					setInviteOnly(bool enabled);
	bool					isTopicRestricted(void) const;
	void					setTopicRestricted(bool enabled);
	bool					hasKey(void) const;
	const std::string&		getKey(void) const;
	void					setKey(const std::string& key);
	void					clearKey(void);
	bool					hasUserLimit(void) const;
	std::size_t				getUserLimit(void) const;
	void					setUserLimit(std::size_t limit);
	void					clearUserLimit(void);

	bool					canJoin(int fd, const std::string& key, int& errCode) const;
	void					addMember(int fd, bool asOp = false);
	void					removeMember(int fd);
	bool					isMember(int fd) const;
	bool					isOperator(int fd) const;
	void					setOperator(int fd, bool enabled);
	bool					isInvited(int fd) const;
	void					invite(int fd);
	void					removeInvite(int fd);

	bool					empty(void) const;
	std::size_t				memberCount(void) const;
	const std::set<int>&	getMembers(void) const;
	std::string				getModeString(bool showSecrets) const;
};

#endif /* CHANNEL_HPP */
