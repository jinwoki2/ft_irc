#include "MessagingCommands.hpp"
#include <set>
#include <string>
#include <vector>
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "ISender.hpp"
#include "IrcCaseMapping.hpp"
#include "Message.hpp"
#include "NumericCode.hpp"
#include "ReplyBuilder.hpp"

/* ------------------------------------------------------------------------- */
//	Target Splitting & Routing Helpers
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

static bool	isChannelTarget(const std::string& target)
{
	return (!target.empty() && (target[0] == '#' || target[0] == '&'));
}

// RFC 2812 3.3.1 (401 / 404): missing channel returns 401 ERR_NOSUCHNICK ("No such nick/channel");
// non-members receive 404 ERR_CANNOTSENDTOCHAN (channels enforce no-external-messages by default).
static void	deliverToChannel(const CommandContext& ctx,
							 const Client& client,
							 const std::string& cmdName,
							 const std::string& target,
							 const std::string& text,
							 bool allowErrors)
{
	Channel*	chan = (ctx.channels != NULL) ? ctx.channels->find(target) : NULL;

	if (chan == NULL) {
		if (allowErrors) {
			std::vector<std::string>	params(1, target);
			ctx.sendNumeric(client, ERR_NOSUCHNICK, params, "No such nick/channel");
		}
		return ;
	}
	if (!chan->isMember(client.getFd())) {
		if (allowErrors) {
			std::vector<std::string>	params(1, chan->getName());
			ctx.sendNumeric(client, ERR_CANNOTSENDTOCHAN, params, "Cannot send to channel");
		}
		return ;
	}

	std::vector<std::string>	params(1, chan->getName());
	ctx.broadcastChannel(
		*chan,
		ctx.replyBuilder.buildEvent(client.getPrefix(), cmdName, params, text),
		client.getFd());
}

// RFC 2812 3.3.1: unregistered nicknames are not routable destinations and return 401.
static void	deliverToUser(const CommandContext& ctx,
						  const Client& client,
						  const std::string& cmdName,
						  const std::string& target,
						  const std::string& text,
						  bool allowErrors)
{
	Client*	recipient = ctx.clients.findByNick(target);

	if (recipient == NULL || !recipient->isRegistered()) {
		if (allowErrors) {
			std::vector<std::string>	params(1, target);
			ctx.sendNumeric(client, ERR_NOSUCHNICK, params, "No such nick/channel");
		}
		return ;
	}

	std::vector<std::string>	params(1, recipient->getNickname());
	ctx.sender.send(
		recipient->getFd(),
		ctx.replyBuilder.buildEvent(client.getPrefix(), cmdName, params, text));
}

static void	deliverMessage(const CommandContext& ctx,
						   const Client& client,
						   const Message& msg,
						   const std::string& cmdName,
						   bool allowErrors)
{
	if (!client.isRegistered())
		return ;

	if (msg.paramCount() < 1 || msg.getParam(0).empty()) {
		if (allowErrors)
			ctx.sendNumeric(client, ERR_NORECIPIENT, "No recipient given (" + cmdName + ")");
		return ;
	}
	if (msg.paramCount() < 2 || msg.getParam(1).empty()) {
		if (allowErrors)
			ctx.sendNumeric(client, ERR_NOTEXTTOSEND, "No text to send");
		return ;
	}

	const std::string&			text = msg.getParam(1);
	std::vector<std::string>	targets = splitComma(msg.getParam(0));
	std::set<std::string>		seenNorm;

	for (std::size_t i = 0; i < targets.size(); ++i) {
		const std::string&	target = targets[i];
		if (!seenNorm.insert(IrcCaseMapping::normalize(target)).second)
			continue;
		if (isChannelTarget(target))
			deliverToChannel(ctx, client, cmdName, target, text, allowErrors);
		else
			deliverToUser(ctx, client, cmdName, target, text, allowErrors);
	}
}

/**
 * RFC 2812 3.3.1 — PRIVMSG
 * 
 *   Parameters: <msgtarget> <text to be sent>
 * 
 *     - <msgtarget>: recipient nickname or channel name, or comma-separated list 
 * 					  (e.g. `PRIVMSG #a,bob :hello`).
 *     - <text to be sent>: message body to deliver 
 * 							(trailing parameter when containing spaces).
 *   Numerics:
 *     - 451 ERR_NOTREGISTERED    (handled by CommandDispatcher)
 *     - 411 ERR_NORECIPIENT      (missing or empty <msgtarget>)
 *     - 412 ERR_NOTEXTTOSEND     (missing or empty <text to be sent>)
 *     - 401 ERR_NOSUCHNICK       (unknown/unregistered nick or non-existent channel)
 *     - 404 ERR_CANNOTSENDTOCHAN (sender is not a member of the target channel)
 *     - Omitted (N/A in mandatory single-server scope):
 *       407 ERR_TOOMANYTARGETS	(too many/ambiguous targets; 
 * 								 this implementation deduplicates targets and sends once) 
 *       413 ERR_NOTOPLEVEL (no toplevel domain in server/host mask),
 *       414 ERR_WILDTOPLEVEL (wildcard in toplevel domain of server/host mask),
 *       301 RPL_AWAY (auto-reply when recipient is AWAY)
 *
 *   Behavior:
 *     - minParams() returns 0 so missing params emit RFC-specific 411/412 instead of 461.
 *     - <msgtarget> supports comma-separated targets (e.g. `PRIVMSG #a,bob :hello`);
 *       duplicate targets under RFC case mapping are deduplicated per command
 *       (e.g. `PRIVMSG #a,#A,bob,BOB{}^,bob[]~ :hello` sends once each to `#a` and `bob`).
 *     - Channel messages exclude the sender via `broadcastChannel(..., client.getFd())`.
 */

bool	PrivmsgCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	PrivmsgCommand::minParams(void) const
{
	return (0);
}

void	PrivmsgCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	deliverMessage(ctx, client, msg, "PRIVMSG", true);
}

/**
 * RFC 2812 3.3.2 — NOTICE
 * 
 *   Parameters: <msgtarget> <text>
 * 
 *     - <msgtarget>: recipient nickname or channel name, or comma-separated list.
 * 					  (e.g. `NOTICE #a,bob :hi`)
 *     - <text>: message body to deliver. 
 * 				 (trailing parameter when containing spaces)
 *   Numerics:
 *     - None (RFC 2812 3.3.2: "Automatic replies MUST NEVER be sent in response
 *       to a NOTICE message.")
 *
 *   Behavior:
 *     - Both requiresRegistration() and minParams() return false/0 so CommandDispatcher
 * 		 never emits 451 or 461; unregistered clients, missing params, unknown targets,
 *   	 and non-member channels are all silently ignored.
 *     - Delivery routing for valid registered targets is identical to PRIVMSG.
 */

bool	NoticeCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	NoticeCommand::minParams(void) const
{
	return (0);
}

void	NoticeCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	deliverMessage(ctx, client, msg, "NOTICE", false);
}
