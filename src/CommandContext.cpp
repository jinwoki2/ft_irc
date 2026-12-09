#include "CommandContext.hpp"
#include "Client.hpp"
#include "ISender.hpp"
#include "ReplyBuilder.hpp"

CommandContext::CommandContext(ClientRegistry& clients,
							   ReplyBuilder& replyBuilder,
							   ISender& sender,
							   IClock& clock,
							   const std::string& serverName,
							   const std::string& password,
							   const std::string& createdAt,
							   ChannelRegistry* channels)
	: clients(clients),
	  channels(channels),
	  replyBuilder(replyBuilder),
	  sender(sender),
	  clock(clock),
	  serverName(serverName),
	  password(password),
	  createdAt(createdAt)
{
}

void	CommandContext::sendNumeric(const Client& client,
									int code,
									const std::vector<std::string>& params,
									const std::string& trailing) const
{
	this->sender.send(
		client.getFd(),
		this->replyBuilder.buildNumeric(client.getNickname(), code, params, trailing));
}

void	CommandContext::sendNumeric(const Client& client,
									int code,
									const std::string& trailing) const
{
	std::vector<std::string>	noParams;

	this->sendNumeric(client, code, noParams, trailing);
}

void	CommandContext::sendWelcome(const Client& client) const
{
	std::vector<std::string>	lines = this->replyBuilder.buildWelcome(client, this->createdAt);

	for (std::vector<std::string>::const_iterator it = lines.begin();
		 it != lines.end(); ++it)
	{
		this->sender.send(client.getFd(), *it);
	}
}

void	CommandContext::tryWelcome(Client& client) const
{
	if (client.tryCompleteRegistration())
		this->sendWelcome(client);
}

void	CommandContext::broadcastPeers(const Client& client,
									   const std::string& raw,
									   bool includeSelf) const
{
	// Channel peer fan-out will be wired when ChannelRegistry (S2-1) is added.
	if (includeSelf)
		this->sender.send(client.getFd(), raw);
}
