#ifndef CHANNELREGISTRY_HPP
# define CHANNELREGISTRY_HPP

# include <map>
# include <string>
# include <vector>

class Channel;
class Client;

class ChannelRegistry
{
private:
	std::map<std::string, Channel*>	_byNormName;

	ChannelRegistry(const ChannelRegistry&);
	ChannelRegistry&	operator=(const ChannelRegistry&);

public:
	ChannelRegistry(void);
	~ChannelRegistry(void);

	Channel*					find(const std::string& name) const;
	Channel&					getOrCreate(const std::string& name,
											const Client& creator,
											bool& created);
	void						removeIfEmpty(const std::string& name);
	std::vector<Channel*>		getAllChannels(void) const;
	std::vector<Channel*>		getChannelsOf(int fd) const;
	void						purgeClient(int fd);
	std::vector<std::string>	removeClientFromAll(int fd);
};

#endif /* CHANNELREGISTRY_HPP */
