#ifndef CONNECTIONCOMMANDS_HPP
# define CONNECTIONCOMMANDS_HPP

# include "ACommand.hpp"

class PassCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class NickCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class UserCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class CapCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class PingCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class PongCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

class QuitCommand : public ACommand
{
public:
	virtual bool		requiresRegistration(void) const;
	virtual std::size_t	minParams(void) const;
	virtual void		execute(CommandContext& ctx, Client& client, const Message& msg);
};

#endif /* CONNECTIONCOMMANDS_HPP */
