#ifndef COMMANDCONTEXT_HPP
# define COMMANDCONTEXT_HPP

# include <cstddef>
# include <string>
# include <vector>

class Channel;
class ChannelRegistry;
class Client;
class ClientRegistry;
class IClock;
class ISender;
class ReplyBuilder;

class CommandContext
{
private:
	void	sendWelcome(const Client& client) const;

public:
	ClientRegistry&		clients;
	ChannelRegistry*	channels;
	ReplyBuilder&		replyBuilder;
	ISender&			sender;
	IClock&				clock;
	std::string			serverName;
	std::string			password;
	std::string			createdAt;

	CommandContext(ClientRegistry& clients,
				   ReplyBuilder& replyBuilder,
				   ISender& sender,
				   IClock& clock,
				   const std::string& serverName,
				   const std::string& password,
				   const std::string& createdAt,
				   ChannelRegistry* channels = NULL);

	void	sendNumeric(const Client& client,
						int code,
						const std::vector<std::string>& params,
						const std::string& trailing) const;
	void	sendNumeric(const Client& client,
						int code,
						const std::string& trailing) const;
	void	tryWelcome(Client& client) const;
	void	broadcastChannel(const Channel& chan,
							 const std::string& raw,
							 int excludeFd = -1) const;
	void	broadcastPeers(const Client& client,
						   const std::string& raw,
						   bool includeSelf) const;
};

#endif /* COMMANDCONTEXT_HPP */
