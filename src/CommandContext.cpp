#include "CommandContext.hpp"
#include <set>
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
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

/**
 * Channel-scoped broadcast to all members of a single channel.
 * - excludeFd == -1 (default): send to everyone including sender (JOIN/PART/TOPIC/KICK/MODE).
 * - excludeFd == client.getFd(): skip sender to avoid echoing own messages (PRIVMSG/NOTICE).
 */
void	CommandContext::broadcastChannel(const Channel& chan,
										 const std::string& raw,
										 int excludeFd) const
{
	const std::set<int>&	members = chan.getMembers();

	for (std::set<int>::const_iterator it = members.begin();
		 it != members.end(); ++it)
	{
		if (*it != excludeFd)
			this->sender.send(*it, raw);
	}
}

/**
 * Client-scoped broadcast across all shared channels, deduplicated per peer fd
 * (so a peer sharing multiple channels receives NICK/QUIT only once).
 * - includeSelf == true: also echo to client even if in 0 channels (post-reg NICK).
 * - includeSelf == false: notify shared peers only (QUIT / onDisconnect).
 */
void	CommandContext::broadcastPeers(const Client& client,
									   const std::string& raw,
									   bool includeSelf) const
{
	std::set<int>	targets;
	int				selfFd = client.getFd();

	if (includeSelf)
		targets.insert(selfFd);

	if (this->channels != NULL) {
		std::vector<Channel*>	joined = this->channels->getChannelsOf(selfFd);
		for (std::vector<Channel*>::const_iterator chIt = joined.begin();
			 chIt != joined.end(); ++chIt)
		{
			const std::set<int>&	members = (*chIt)->getMembers();
			for (std::set<int>::const_iterator mIt = members.begin();
				 mIt != members.end(); ++mIt)
			{
				if (*mIt != selfFd)
					targets.insert(*mIt);
			}
		}
	}

	for (std::set<int>::const_iterator it = targets.begin();
		 it != targets.end(); ++it)
	{
		this->sender.send(*it, raw);
	}
}
