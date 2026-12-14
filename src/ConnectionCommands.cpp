#include "ConnectionCommands.hpp"
#include <new>
#include <string>
#include <vector>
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
//	toUpper
/* ------------------------------------------------------------------------- */

static bool	isLower(char c)
{
	return ('a' <= c && c <= 'z');
}

static std::string	toUpper(const std::string& str)
{
	std::string	res(str);

	for (std::string::iterator it = res.begin(); it != res.end(); ++it) {
		if (isLower(*it))
			*it = static_cast<char>(*it - ('a' - 'A'));
	}
	return (res);
}

/* ------------------------------------------------------------------------- */
//	PassCommand (RFC 2812 3.1.1)
/* ------------------------------------------------------------------------- */

bool	PassCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	PassCommand::minParams(void) const
{
	return (1);
}

void	PassCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (client.isRegistered()) {
		ctx.sendNumeric(client, ERR_ALREADYREGISTRED, "You may not reregister");
		return ;
	}
	if (msg.getParam(0) != ctx.password) {
		ctx.sendNumeric(client, ERR_PASSWDMISMATCH, "Password incorrect");
		return ;
	}
	client.acceptPassword();
	ctx.tryWelcome(client);
}

/* ------------------------------------------------------------------------- */
//	NickCommand (RFC 2812 3.1.2)
/* ------------------------------------------------------------------------- */

bool	NickCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	NickCommand::minParams(void) const
{
	return (0);
}

void	NickCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (msg.paramCount() < 1 || msg.getParam(0).empty()) {
		ctx.sendNumeric(client, ERR_NONICKNAMEGIVEN, "No nickname given");
		return ;
	}

	const std::string&	newNick = msg.getParam(0);
	if (!IrcCaseMapping::isValidNickname(newNick)) {
		std::vector<std::string>	params(1, newNick);
		ctx.sendNumeric(client, ERR_ERRONEUSNICKNAME, params, "Erroneus nickname");
		return ;
	}

	Client*	existing = ctx.clients.findByNick(newNick);
	if (existing != NULL && existing->getFd() != client.getFd()) {
		std::vector<std::string>	params(1, newNick);
		ctx.sendNumeric(client, ERR_NICKNAMEINUSE, params, "Nickname is already in use");
		return ;
	}

	if (client.isRegistered()) {
		std::string					oldPrefix = client.getPrefix();
		std::vector<std::string>	noParams;
		ctx.clients.updateNick(client, newNick);
		ctx.broadcastPeers(
			client,
			ctx.replyBuilder.buildEvent(oldPrefix, "NICK", noParams, newNick),
			true);
		return ;
	}

	ctx.clients.updateNick(client, newNick);
	ctx.tryWelcome(client);
}

/* ------------------------------------------------------------------------- */
//	UserCommand (RFC 2812 3.1.3)
/* ------------------------------------------------------------------------- */

bool	UserCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	UserCommand::minParams(void) const
{
	return (4);
}

void	UserCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (client.isRegistered()) {
		ctx.sendNumeric(client, ERR_ALREADYREGISTRED, "You may not reregister");
		return ;
	}

	const std::string&	username = msg.getParam(0);
	const std::string&	realname = msg.getParam(3);
	if (username.empty()) {
		std::vector<std::string>	params(1, msg.getCommand());
		ctx.sendNumeric(client, ERR_NEEDMOREPARAMS, params, "Not enough parameters");
		return ;
	}

	client.setUserInfo(username, realname);
	ctx.tryWelcome(client);
}

/* ------------------------------------------------------------------------- */
//	CapCommand (IRCv3 CAP LS / END)
/* ------------------------------------------------------------------------- */

static void	sendCapReply(CommandContext& ctx,
						 const Client& client,
						 const std::string& subCmd,
						 const std::string& trailing)
{
	std::string	target = client.getNickname().empty() ? "*" : client.getNickname();

	ctx.sender.send(
		client.getFd(),
		":" + ctx.serverName + " CAP " + target + " " + subCmd + " :" + trailing + "\r\n");
}

bool	CapCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	CapCommand::minParams(void) const
{
	return (1);
}

void	CapCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	std::string	subCmd = toUpper(msg.getParam(0));

	if (subCmd == "LS") {
		if (!client.isRegistered())
			client.setCapNegotiating(true);
		sendCapReply(ctx, client, "LS", "");
	}
	else if (subCmd == "LIST") {
		sendCapReply(ctx, client, "LIST", "");
	}
	else if (subCmd == "REQ") {
		std::string	requested = (msg.paramCount() >= 2) ? msg.getParam(1) : "";
		sendCapReply(ctx, client, "NAK", requested);
	}
	else if (subCmd == "END") {
		client.setCapNegotiating(false);
		ctx.tryWelcome(client);
	}
}

/* ------------------------------------------------------------------------- */
//	PingCommand (RFC 2812 3.7.2)
/* ------------------------------------------------------------------------- */

bool	PingCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	PingCommand::minParams(void) const
{
	return (0);
}

void	PingCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	if (msg.paramCount() < 1 || msg.getParam(0).empty()) {
		ctx.sendNumeric(client, ERR_NOORIGIN, "No origin specified");
		return ;
	}

	std::vector<std::string>	params(1, ctx.serverName);
	ctx.sender.send(
		client.getFd(),
		ctx.replyBuilder.buildEvent(ctx.serverName, "PONG", params, msg.getParam(0)));
}

/* ------------------------------------------------------------------------- */
//	PongCommand (RFC 2812 3.7.3)
/* ------------------------------------------------------------------------- */

bool	PongCommand::requiresRegistration(void) const
{
	return (true);
}

std::size_t	PongCommand::minParams(void) const
{
	return (0);
}

void	PongCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	(void)ctx;
	(void)client;
	(void)msg;
}

/* ------------------------------------------------------------------------- */
//	QuitCommand (RFC 2812 3.1.7)
/* ------------------------------------------------------------------------- */

bool	QuitCommand::requiresRegistration(void) const
{
	return (false);
}

std::size_t	QuitCommand::minParams(void) const
{
	return (0);
}

void	QuitCommand::execute(CommandContext& ctx, Client& client, const Message& msg)
{
	int	fd = client.getFd();

	// Best-effort notifications: OOM while formatting peer QUIT or ERROR must
	// never prevent closing the connection or purging channel/client state.
	try {
		std::string	reason = (msg.paramCount() >= 1) ? msg.getParam(0) : "Client Quit";
		std::string	host = client.getHost();

		if (client.isRegistered()) {
			std::vector<std::string>	noParams;
			ctx.broadcastPeers(
				client,
				ctx.replyBuilder.buildEvent(client.getPrefix(), "QUIT", noParams, reason),
				false);
		}
		ctx.sender.send(
			fd,
			ctx.replyBuilder.buildError("Closing Link: " + host + " (" + reason + ")"));
	}
	catch (const std::bad_alloc&) {
	}

	try {
		ctx.sender.close(fd);
	}
	catch (const std::bad_alloc&) {
	}
	if (ctx.channels != NULL)
		ctx.channels->purgeClient(fd);
	ctx.clients.remove(fd);
}
