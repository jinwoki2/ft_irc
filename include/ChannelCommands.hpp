#ifndef CHANNELCOMMANDS_HPP
# define CHANNELCOMMANDS_HPP

# include "ACommand.hpp"

class JoinCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class PartCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class NamesCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

#endif /* CHANNELCOMMANDS_HPP */
