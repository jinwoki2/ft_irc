#include "ChannelCommands.hpp"
#include <set>
#include <string>
#include <vector>
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "IrcCaseMapping.hpp"
#include "Message.hpp"
#include "NumericCode.hpp"
#include "ReplyBuilder.hpp"

/* ------------------------------------------------------------------------- */
//	splitComma
/* ------------------------------------------------------------------------- */

static std::vector<std::string>	splitComma(const std::string& str)
{
	std::vector<std::string>	tokens;
	std::size_t					start = 0;

	while (true) {
		std::size_t	comma = str.find(',', start);
		if (comma == std::string::npos) {
			tokens.push_back(str.substr(start));
			break;
		}
		tokens.push_back(str.substr(start, comma - start));
		start = comma + 1;
	}
	return (tokens);
}

/* ------------------------------------------------------------------------- */
//	NAMES Replies (353 RPL_NAMREPLY / 366 RPL_ENDOFNAMES)
/* ------------------------------------------------------------------------- */

// RFC 2812 5.1 (353 RPL_NAMREPLY) & 2.3 (512-byte wire limit):
// "=" denotes a public channel (vs. "*" private / "@" secret).
// Splits long member lists across multiple 353 replies so every line stays <= 512 bytes
// without dropping nicknames or splitting '@' operator prefixes.
static void	sendNamReply(const CommandContext& ctx,
						 const Client& client,
						 const Channel& chan)
{
	std::string	targetNick = client.getNickname().empty() ? "*" : client.getNickname();
	// ":<server> 353 <targetNick> = <chanName> :<names>\r\n" -> 13 fixed framing bytes
	const std::size_t	headerLen = 13 + ctx.serverName.size()
									+ targetNick.size() + chan.getName().size();
	const std::size_t	maxListLen = (headerLen < 512) ? (512 - headerLen) : 0;

	std::vector<std::string>	params;
	params.reserve(2);
	params.push_back("=");
	params.push_back(chan.getName());

	std::string				batch;
	bool					sentAny = false;
	const std::set<int>&	members = chan.getMembers();

	for (std::set<int>::const_iterator it = members.begin();
		 it != members.end(); ++it)
	{
		Client*	member = ctx.clients.findByFd(*it);
		if (member == NULL)
			continue;

		std::string	entry = chan.isOperator(*it)
							? ("@" + member->getNickname())
							: member->getNickname();
		std::size_t	needed = batch.empty() ? entry.size() : (1 + entry.size());

		if (!batch.empty() && batch.size() + needed > maxListLen) {
			ctx.sendNumeric(client, RPL_NAMREPLY, params, batch);
			batch.clear();
			sentAny = true;
		}
		if (!batch.empty())
			batch += ' ';
		batch += entry;
	}
	if (!batch.empty() || !sentAny)
		ctx.sendNumeric(client, RPL_NAMREPLY, params, batch);
}

// RFC 2812 5.1 (366 RPL_ENDOFNAMES): marks end of 353 list (target is "*" for no-arg NAMES).
// Note: "End of /NAMES list" is a widespread ircd convention (RFC prose omits '/'); clients key off 366.
static void	sendEndOfNames(const CommandContext& ctx,
						   const Client& client,
						   const std::string& target)
{
	std::vector<std::string>	params(1, target);

	ctx.sendNumeric(client, RPL_ENDOFNAMES, params, "End of /NAMES list");
}

/* ------------------------------------------------------------------------- */
//	JoinCommand (RFC 2812 3.2.1)
/* ------------------------------------------------------------------------- */

/**
 * RFC 2812 3.2.1 — JOIN
 *   Parameters: ( <channel> *( "," <channel> ) [ <key> *( "," <key> ) ] ) / "0"
 *   Numerics:
 *     - 461 ERR_NEEDMOREPARAMS (handled by CommandDispatcher)
 *     - 403 ERR_NOSUCHCHANNEL  (invalid channel name)
 *     - 471 ERR_CHANNELISFULL  (+l user limit reached)
 *     - 473 ERR_INVITEONLYCHAN (+i and client not invited)
 *     - 475 ERR_BADCHANNELKEY  (+k key missing or mismatched)
 *     - 332 RPL_TOPIC          (sent only if a topic is set; 331 is omitted on JOIN)
 *     - 353 RPL_NAMREPLY / 366 RPL_ENDOFNAMES
 *     - Omitted (N/A in mandatory single-server scope):
 *       474 ERR_BANNEDFROMCHAN, 405 ERR_TOOMANYCHANNELS, 476 ERR_BADCHANMASK,
 *       407 ERR_TOOMANYTARGETS, 437 ERR_UNAVAILRESOURCE
 *
 * - "0": leaves all currently joined channels, broadcasting PART to each and pruning empty ones.
 * - <key> *( "," <key> ): positional 1:1 match with channels; empty segments are preserved
 *   (e.g. `JOIN #a,#b,#c k1,,k3` maps #a->k1, #b->"", #c->k3).
 * - Creating a new channel grants the creator +o; re-joining an already-joined channel is a no-op.
 * - On success (RFC 2812 3.2.1): broadcast JOIN confirmation to the joining user and existing
 *   members, then send 332 (if topic set), 353 (including the joining user), and 366.
 * - Replies echo the channel's canonical creation-time case (`chan.getName()`).
 */

//* ------------------------------------------------------------------------- */
//	Join helpers 
/* ------------------------------------------------------------------------- */

static std::string	joinErrorText(int errCode)
{
	if (errCode == ERR_INVITEONLYCHAN)
		return ("Cannot join channel (+i)");
	if (errCode == ERR_BADCHANNELKEY)
		return ("Cannot join channel (+k)");
	if (errCode == ERR_CHANNELISFULL)
		return ("Cannot join channel (+l)");
	return ("Cannot join channel");
}

static void	notifyChannelJoined(const CommandContext& ctx,
								const Client& client,
								const Channel& chan)
{
	std::vector<std::string>	joinParams(1, chan.getName());

	ctx.broadcastChannel(
		chan,
		ctx.replyBuilder.buildEvent(client.getPrefix(), "JOIN", joinParams, ""));
	if (chan.hasTopic()) {
		std::vector<std::string>	topicParams(1, chan.getName());
		ctx.sendNumeric(client, RPL_TOPIC, topicParams, chan.getTopic());
	}
	sendNamReply(ctx, client, chan);
	sendEndOfNames(ctx, client, chan.getName());
}

static void	joinSingleChannel(CommandContext& ctx,
							  const Client& client,
							  const std::string& name,
							  const std::string& key)
{
	if (!IrcCaseMapping::isValidChannelName(name)) {
		std::vector<std::string>	params(1, name);
		ctx.sendNumeric(client, ERR_NOSUCHCHANNEL, params, "No such channel");
		return ;
	}

	bool		created = false;
	Channel&	chan = ctx.channels->getOrCreate(name, client, created);
	if (!created) {
		if (chan.isMember(client.getFd()))
			return ;

		int	errCode = 0;
		if (!chan.canJoin(client.getFd(), key, errCode)) {
			std::vector<std::string>	params(1, chan.getName());
			ctx.sendNumeric(client, errCode, params, joinErrorText(errCode));
			return ;
		}
		chan.addMember(client.getFd(), false);
	}
	notifyChannelJoined(ctx, client, chan);
}

static void	leaveAllChannels(CommandContext& ctx, const Client& client)
{
	std::vector<Channel*>	joined = ctx.channels->getChannelsOf(client.getFd());

	for (std::vector<Channel*>::iterator it = joined.begin();
		 it != joined.end(); ++it)
	{
		std::string					chanName = (*it)->getName();
		std::vector<std::string>	params(1, chanName);

		ctx.broadcastChannel(
			**it,
			ctx.replyBuilder.buildEvent(client.getPrefix(), "PART", params, ""));
		(*it)->removeMember(client.getFd());
		ctx.channels->removeIfEmpty(chanName);
	}
}

//* ------------------------------------------------------------------------- */
//	Join Main 
/* ------------------------------------------------------------------------- */

bool	JoinCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	JoinCommand::minParams(void) const
{
	return (1);
}

void	JoinCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (ctx.channels == NULL)
		return ;

	if (msg.getParam(0) == "0") {
		leaveAllChannels(ctx, client);
		return ;
	}

	std::vector<std::string>	chanNames = splitComma(msg.getParam(0));
	std::vector<std::string>	keys;
	if (msg.paramCount() >= 2)
		keys = splitComma(msg.getParam(1));

	for (std::size_t i = 0; i < chanNames.size(); ++i) {
		std::string	key = (i < keys.size()) ? keys[i] : "";
		joinSingleChannel(ctx, client, chanNames[i], key);
	}
}

/* ------------------------------------------------------------------------- */
//	PartCommand (RFC 2812 3.2.2)
/* ------------------------------------------------------------------------- */

/**
 * RFC 2812 3.2.2 — PART
 *   Parameters: <channel> *( "," <channel> ) [ <Part Message> ]
 *   Numerics:
 *     - 461 ERR_NEEDMOREPARAMS (handled by CommandDispatcher)
 *     - 403 ERR_NOSUCHCHANNEL
 *     - 442 ERR_NOTONCHANNEL
 *
 * - <channel> *( "," <channel> ): 1+ comma-separated channels (e.g. `PART #a`, `PART #a,#b`).
 *   Spaces are NOT channel separators; anything after the first space is <Part Message>.
 * - [ <Part Message> ]: optional reason (e.g. `PART #a,#b :going home`).
 * - Copies channel name by value before `removeIfEmpty()` to avoid UAF when deleting an empty channel.
 */

bool	PartCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	PartCommand::minParams(void) const
{
	return (1);
}

void	PartCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (ctx.channels == NULL)
		return ;

	std::vector<std::string>	chanNames = splitComma(msg.getParam(0));
	std::string					reason = (msg.paramCount() >= 2) ? msg.getParam(1) : "";

	for (std::size_t i = 0; i < chanNames.size(); ++i) {
		const std::string&	name = chanNames[i];
		Channel*			chan = ctx.channels->find(name);

		if (chan == NULL) {
			std::vector<std::string>	params(1, name);
			ctx.sendNumeric(client, ERR_NOSUCHCHANNEL, params, "No such channel");
			continue;
		}
		if (!chan->isMember(client.getFd())) {
			std::vector<std::string>	params(1, chan->getName());
			ctx.sendNumeric(client, ERR_NOTONCHANNEL, params, "You're not on that channel");
			continue;
		}

		std::string					chanName = chan->getName();
		std::vector<std::string>	params(1, chanName);
		ctx.broadcastChannel(
			*chan,
			ctx.replyBuilder.buildEvent(client.getPrefix(), "PART", params, reason));
		chan->removeMember(client.getFd());
		ctx.channels->removeIfEmpty(chanName);
	}
}

/* ------------------------------------------------------------------------- */
//	NamesCommand (RFC 2812 3.2.5)
/* ------------------------------------------------------------------------- */

/**
 * RFC 2812 3.2.5 — NAMES
 *   Parameters: [ <channel> *( "," <channel> ) [ <target> ] ]
 *   Numerics:
 *     - 353 RPL_NAMREPLY    (channel members with '@' prefix for operators)
 *     - 366 RPL_ENDOFNAMES  (sent per requested channel even if missing, or "*" when omitted)
 *     - Omitted (N/A on single server): 402 ERR_NOSUCHSERVER
 *
 * - [ ... ]: optional; omitting params (e.g. `NAMES`) lists all channels (353 each) + single 366 "*".
 * - *( "," <channel> ): 0+ comma-separated channels (e.g. `NAMES #a`, `NAMES #a,#b,#c`);
 *   non-existent channels receive 366 only (no 403).
 * - [ <target> ]: optional target server (e.g. `NAMES #a,#b server2`; unused on single server).
 */

bool	NamesCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	NamesCommand::minParams(void) const
{
	return (0);
}

void	NamesCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (ctx.channels == NULL)
		return ;

	if (msg.paramCount() == 0 || msg.getParam(0).empty()) {
		std::vector<Channel*>	all = ctx.channels->getAllChannels();
		for (std::vector<Channel*>::const_iterator it = all.begin();
			 it != all.end(); ++it)
		{
			sendNamReply(ctx, client, **it);
		}
		sendEndOfNames(ctx, client, "*");
		return ;
	}

	std::vector<std::string>	chanNames = splitComma(msg.getParam(0));
	for (std::size_t i = 0; i < chanNames.size(); ++i) {
		Channel*	chan = ctx.channels->find(chanNames[i]);
		if (chan != NULL) {
			sendNamReply(ctx, client, *chan);
			sendEndOfNames(ctx, client, chan->getName());
		}
		else {
			sendEndOfNames(ctx, client, chanNames[i]);
		}
	}
}
