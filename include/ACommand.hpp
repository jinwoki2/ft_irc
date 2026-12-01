#ifndef ACOMMAND_HPP
# define ACOMMAND_HPP

# include <cstddef>

class Client;
class CommandContext;
class Message;

class ACommand
{
public:
	virtual ~ACommand(void) {}

	virtual bool		requiresRegistration(void) const { return (true); }
	virtual std::size_t	minParams(void) const { return (0); }
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg) = 0;
};

#endif /* ACOMMAND_HPP */
