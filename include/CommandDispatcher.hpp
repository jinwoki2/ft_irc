#ifndef COMMANDDISPATCHER_HPP
# define COMMANDDISPATCHER_HPP

# include <map>
# include <string>

class ACommand;
class Client;
class CommandContext;
class Message;

class CommandDispatcher
{
private:
	std::map<std::string, ACommand*>	_commands;

	CommandDispatcher(const CommandDispatcher&);
	CommandDispatcher&	operator=(const CommandDispatcher&);

public:
	CommandDispatcher(void);
	~CommandDispatcher(void);

	// Takes ownership of cmd (deletes cmd on OOM or replacement).
	void	registerCommand(const std::string& name, ACommand* cmd);
	void	dispatch(CommandContext& ctx, Client& client, const Message& msg) const;
};

#endif /* COMMANDDISPATCHER_HPP */
