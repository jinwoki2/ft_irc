#include "ModeCommand.hpp"
#include <cstddef>
#include <string>
#include <vector>
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "IModeHandler.hpp"
#include "IrcCaseMapping.hpp"
#include "Message.hpp"
#include "ModeHandlers.hpp"
#include "NumericCode.hpp"
#include "ReplyBuilder.hpp"

/* ------------------------------------------------------------------------- */
//	Mode Helpers
/* ------------------------------------------------------------------------- */

static bool	isChannelTarget(const std::string& target)
{
	return (!target.empty() && (target[0] == '#' || target[0] == '&'));
}

static bool	hasNonSignChar(const std::string& modeStr)
{
	for (std::size_t i = 0; i < modeStr.size(); ++i) {
		if (modeStr[i] != '+' && modeStr[i] != '-')
			return (true);
	}
	return (false);
}

/* ------------------------------------------------------------------------- */
//	ModeCommand (RFC 2812 3.1.5 User MODE / 3.2.3 Channel MODE)
/* ------------------------------------------------------------------------- */

/**
 * RFC 2812 3.1.5 (User MODE) / 3.2.3 (Channel MODE) — MODE
 *   Parameters:
 *     - User:    <nickname> *( ( "+" / "-" ) *( "i" / "w" / "o" / "O" / "r" ) )
 *     - Channel: <channel> *( ( "-" / "+" ) *<modes> *<modeparams> )
 *   Numerics:
 *     - 451 ERR_NOTREGISTERED    (handled by CommandDispatcher)
 *     - 461 ERR_NEEDMOREPARAMS   (dispatcher for <1 param, or missing required mode param)
 *     - 401 ERR_NOSUCHNICK       (unknown/unregistered user target or +o/-o target)
 *     - 403 ERR_NOSUCHCHANNEL    (unknown channel target, checked before ban-list query)
 *     - 441 ERR_USERNOTINCHANNEL (+o/-o target not on channel)
 *     - 467 ERR_KEYSET           (+k when key is already set)
 *     - 472 ERR_UNKNOWNMODE      (unsupported channel mode char, including +b <mask>)
 *     - 482 ERR_CHANOPRIVSNEEDED (non-operator or non-member modifying channel modes)
 *     - 501 ERR_UMODEUNKNOWNFLAG (unsupported user mode flags; emitted at most once)
 *     - 502 ERR_USERSDONTMATCH   (modifying or querying another registered user's mode)
 *     - 221 RPL_UMODEIS          (own user mode query; returns "+")
 *     - 324 RPL_CHANNELMODEIS    (channel mode query; masks +k with "*" for non-members)
 *     - 368 RPL_ENDOFBANLIST     (Irssi compatibility for `MODE #chan b` / `+b`)
 *     - Omitted (N/A in mandatory scope):
 *       367 RPL_BANLIST, 346/347/348/349, 477 ERR_NOCHANMODES, and RFC 3.2.3's
 *       3-parameter-mode limit per command line.
 *
 * - Parses `params[1]` as a single sequential modestring (matching real ircds & Irssi);
 *   collapses applied sign transitions into one MODE broadcast to all channel members.
 * - No broadcast is emitted if no flag changes channel state (idempotent re-application).
 */

ModeCommand::ModeCommand(void)
	: _handlers()
{
	try {
		this->registerHandler('i', new InviteModeHandler());
		this->registerHandler('t', new TopicModeHandler());
		this->registerHandler('k', new KeyModeHandler());
		this->registerHandler('o', new OperatorModeHandler());
		this->registerHandler('l', new LimitModeHandler());
	}
	catch (...) {
		this->clearHandlers();
		throw;
	}
}

ModeCommand::~ModeCommand(void)
{
	this->clearHandlers();
}

void	ModeCommand::registerHandler(char flag, IModeHandler* handler)
{
	try {
		this->_handlers[flag] = handler;
	}
	catch (...) {
		delete handler;
		throw;
	}
}

void	ModeCommand::clearHandlers(void)
{
	for (std::map<char, IModeHandler*>::iterator it = this->_handlers.begin();
		 it != this->_handlers.end(); ++it)
	{
		delete it->second;
	}
	this->_handlers.clear();
}

bool	ModeCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	ModeCommand::minParams(void) const
{
	return (1);
}

void	ModeCommand::executeUserMode(CommandContext& ctx,
									 const Client& client,
									 const Message& msg) const
{
	const std::string&	targetName = msg.getParam(0);
	Client*				target = ctx.clients.findByNick(targetName);

	if (target == NULL || !target->isRegistered()) {
		std::vector<std::string>	params(1, targetName);
		ctx.sendNumeric(client, ERR_NOSUCHNICK, params, "No such nick/channel");
		return ;
	}
	if (!IrcCaseMapping::equals(targetName, client.getNickname())) {
		ctx.sendNumeric(client, ERR_USERSDONTMATCH, "Cannot change mode for other users");
		return ;
	}
	if (msg.paramCount() == 1) {
		std::vector<std::string>	params(1, "+");
		ctx.sendNumeric(client, RPL_UMODEIS, params, "");
		return ;
	}
	if (hasNonSignChar(msg.getParam(1)))
		ctx.sendNumeric(client, ERR_UMODEUNKNOWNFLAG, "Unknown MODE flag");
}

void	ModeCommand::executeChannelMode(CommandContext& ctx,
										const Client& client,
										const Message& msg) const
{
	if (ctx.channels == NULL)
		return ;

	const std::string&	targetName = msg.getParam(0);
	Channel*			chan = ctx.channels->find(targetName);
	if (chan == NULL) {
		std::vector<std::string>	params(1, targetName);
		ctx.sendNumeric(client, ERR_NOSUCHCHANNEL, params, "No such channel");
		return ;
	}

	if (msg.paramCount() == 1) {
		std::vector<std::string>	params;
		params.reserve(2);
		params.push_back(chan->getName());
		params.push_back(chan->getModeString(chan->isMember(client.getFd())));
		ctx.sendNumeric(client, RPL_CHANNELMODEIS, params, "");
		return ;
	}

	const std::string&	modeStr = msg.getParam(1);
	// Irssi auto-queries `MODE #chan b` on JOIN without requiring operator privileges.
	if (msg.paramCount() == 2 && (modeStr == "b" || modeStr == "+b")) {
		std::vector<std::string>	params(1, chan->getName());
		ctx.sendNumeric(client, RPL_ENDOFBANLIST, params, "End of channel ban list");
		return ;
	}

	if (!chan->isOperator(client.getFd())) {
		std::vector<std::string>	params(1, chan->getName());
		ctx.sendNumeric(client, ERR_CHANOPRIVSNEEDED, params, "You're not channel operator");
		return ;
	}

	bool						adding = true;
	char						lastSign = '\0';
	std::size_t					paramIdx = 2;
	std::string					appliedModes;
	std::vector<std::string>	appliedParams;

	for (std::size_t i = 0; i < modeStr.size(); ++i) {
		char	flag = modeStr[i];
		if (flag == '+') {
			adding = true;
			continue;
		}
		if (flag == '-') {
			adding = false;
			continue;
		}

		std::map<char, IModeHandler*>::const_iterator	it = this->_handlers.find(flag);
		if (it == this->_handlers.end()) {
			std::vector<std::string>	params(1, std::string(1, flag));
			ctx.sendNumeric(client, ERR_UNKNOWNMODE, params, "is unknown mode char to me");
			continue;
		}

		IModeHandler*	handler = it->second;
		std::string		param;
		if (handler->needsParam(adding)) {
			if (paramIdx >= msg.paramCount()) {
				std::vector<std::string>	params(1, "MODE");
				ctx.sendNumeric(client, ERR_NEEDMOREPARAMS, params, "Not enough parameters");
				continue;
			}
			param = msg.getParam(paramIdx++);
		}
		else if (handler->acceptsOptionalParam(adding) && paramIdx < msg.paramCount()) {
			param = msg.getParam(paramIdx++);
		}

		std::string	outApplied;
		if (handler->apply(ctx, *chan, client, adding, param, outApplied)) {
			char	sign = adding ? '+' : '-';
			if (lastSign != sign) {
				appliedModes += sign;
				lastSign = sign;
			}
			appliedModes += flag;
			if (!outApplied.empty())
				appliedParams.push_back(outApplied);
		}
	}

	if (!appliedModes.empty()) {
		std::vector<std::string>	eventParams;
		eventParams.reserve(2 + appliedParams.size());
		eventParams.push_back(chan->getName());
		eventParams.push_back(appliedModes);
		eventParams.insert(eventParams.end(), appliedParams.begin(), appliedParams.end());
		ctx.broadcastChannel(
			*chan,
			ctx.replyBuilder.buildEvent(client.getPrefix(), "MODE", eventParams, ""));
	}
}

void	ModeCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (isChannelTarget(msg.getParam(0)))
		this->executeChannelMode(ctx, client, msg);
	else
		this->executeUserMode(ctx, client, msg);
}
