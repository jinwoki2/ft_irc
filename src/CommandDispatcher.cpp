#include "CommandDispatcher.hpp"
#include <vector>
#include "ACommand.hpp"
#include "Client.hpp"
#include "CommandContext.hpp"
#include "Message.hpp"
#include "NumericCode.hpp"

CommandDispatcher::CommandDispatcher(void)
{
	// declared explicitly because copy is private.
	// _commands default-initializes;
}

CommandDispatcher::~CommandDispatcher(void)
{
	for (std::map<std::string, ACommand*>::iterator it = this->_commands.begin();
		 it != this->_commands.end(); 
		 ++it) {
		delete it->second;
	}
	this->_commands.clear();
}

void	CommandDispatcher::registerCommand(const std::string& name, ACommand* cmd)
{
	if (cmd == NULL)
		return ;

	std::map<std::string, ACommand*>::iterator	it = this->_commands.find(name);
	if (it != this->_commands.end()) {
		if (it->second == cmd)
			return ;
		delete it->second;
		it->second = cmd;
		return ;
	}

	try {
		this->_commands[name] = cmd;
	}
	catch (...) {
		delete cmd;
		throw;
	}
}

void	CommandDispatcher::dispatch(CommandContext& ctx,
									Client& client,
									const Message& msg) const
{
	const std::string&	cmdName = msg.getCommand();
	std::map<std::string, ACommand*>::const_iterator	it = this->_commands.find(cmdName);

	if (it == this->_commands.end()) {
		std::vector<std::string>	params(1, cmdName);
		ctx.sendNumeric(client, ERR_UNKNOWNCOMMAND, params, "Unknown command");
		return ;
	}

	ACommand*	cmd = it->second;
	if (cmd->requiresRegistration() && !client.isRegistered()) {
		ctx.sendNumeric(client, ERR_NOTREGISTERED, "You have not registered");
		return ;
	}

	if (msg.paramCount() < cmd->minParams()) {
		std::vector<std::string>	params(1, cmdName);
		ctx.sendNumeric(client, ERR_NEEDMOREPARAMS, params, "Not enough parameters");
		return ;
	}

	cmd->execute(ctx, client, msg);
}
