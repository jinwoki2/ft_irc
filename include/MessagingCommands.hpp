#ifndef MESSAGINGCOMMANDS_HPP
# define MESSAGINGCOMMANDS_HPP

# include "ACommand.hpp"

class PrivmsgCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class NoticeCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

#endif /* MESSAGINGCOMMANDS_HPP */
