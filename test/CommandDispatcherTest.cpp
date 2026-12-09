#include "CppUTest/TestHarness.h"
#include "ACommand.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "CommandDispatcher.hpp"
#include "FailingNewAllocator.hpp"
#include "Message.hpp"
#include "MessageParser.hpp"
#include "ReplyBuilder.hpp"
#include "SpySender.hpp"
#include "StubClock.hpp"

namespace
{
	class SpyCommand : public ACommand
	{
	private:
		bool		_requiresReg;
		std::size_t	_minParams;
		int&		_callCount;
		bool*		_destroyedFlag;

	public:
		SpyCommand(bool requiresReg, std::size_t minParams, int& callCount, bool* destroyedFlag = NULL)
			: _requiresReg(requiresReg),
			  _minParams(minParams),
			  _callCount(callCount),
			  _destroyedFlag(destroyedFlag)
		{
		}

		virtual ~SpyCommand(void)
		{
			if (this->_destroyedFlag != NULL)
				*(this->_destroyedFlag) = true;
		}

		virtual bool		requiresRegistration(void) const { return (this->_requiresReg); }
		virtual std::size_t	minParams(void) const { return (this->_minParams); }
		virtual void		execute(CommandContext& ctx, Client& client, const Message& msg)
		{
			(void)ctx;
			(void)client;
			(void)msg;
			++this->_callCount;
		}
	};
}

TEST_GROUP(CommandDispatcher)
{
	ClientRegistry*		clients;
	ReplyBuilder*		replyBuilder;
	SpySender*			sender;
	StubClock*			clock;
	CommandContext*		ctx;
	CommandDispatcher*	dispatcher;
	MessageParser		parser;

	void	setup()
	{
		clients = new ClientRegistry();
		replyBuilder = new ReplyBuilder("irc.ft.42");
		sender = new SpySender();
		clock = new StubClock(1700000000, "Mon Nov 30 2026");
		ctx = new CommandContext(*clients, *replyBuilder, *sender, *clock,
								"irc.ft.42", "secret", clock->nowFormatted());
		dispatcher = new CommandDispatcher();
	}

	void	teardown()
	{
		delete dispatcher;
		delete ctx;
		delete clock;
		delete sender;
		delete replyBuilder;
		delete clients;
	}
};

/**
 * RFC 2812 5.2 — 421 ERR_UNKNOWNCOMMAND
 */

TEST(CommandDispatcher, UnknownCommandReplies421)
{
	Client&	client = clients->create(4, "localhost");
	Message	msg;

	CHECK_TRUE(parser.parse("FOOBAR arg1", msg));
	dispatcher->dispatch(*ctx, client, msg);

	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(
		":irc.ft.42 421 * FOOBAR :Unknown command\r\n",
		sender->sent[0].data.c_str());
}

/**
 * RFC 2812 5.2 — 451 ERR_NOTREGISTERED
 */

TEST(CommandDispatcher, RegistrationRequiredCommandRejectsUnregisteredClientWith451)
{
	int		calls = 0;
	Client&	client = clients->create(4, "localhost");
	Message	msg;

	dispatcher->registerCommand("JOIN", new SpyCommand(true, 1, calls));
	CHECK_TRUE(parser.parse("JOIN #42", msg));
	dispatcher->dispatch(*ctx, client, msg);

	LONGS_EQUAL(0, calls);
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(
		":irc.ft.42 451 * :You have not registered\r\n",
		sender->sent[0].data.c_str());
}

/**
 * RFC 2812 5.2 — 461 ERR_NEEDMOREPARAMS
 */

TEST(CommandDispatcher, InsufficientParamsReplies461)
{
	int		calls = 0;
	Client&	client = clients->create(4, "localhost");
	Message	msg;

	dispatcher->registerCommand("PASS", new SpyCommand(false, 1, calls));
	CHECK_TRUE(parser.parse("PASS", msg));
	dispatcher->dispatch(*ctx, client, msg);

	LONGS_EQUAL(0, calls);
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(
		":irc.ft.42 461 * PASS :Not enough parameters\r\n",
		sender->sent[0].data.c_str());
}

/**
 * CommandDispatcher — Execution & Ownership Replacement (RAII)
 */

TEST(CommandDispatcher, ExecutesValidCommandAndReplacesOwnershipCleanly)
{
	int		firstCalls = 0;
	int		secondCalls = 0;
	Client&	client = clients->create(4, "localhost");
	Message	msg;

	client.acceptPassword();
	clients->updateNick(client, "alice");
	client.setUserInfo("alice", "Alice");
	CHECK_TRUE(client.tryCompleteRegistration());

	dispatcher->registerCommand("JOIN", new SpyCommand(true, 1, firstCalls));
	dispatcher->registerCommand("JOIN", new SpyCommand(true, 1, secondCalls));

	CHECK_TRUE(parser.parse("JOIN #42", msg));
	dispatcher->dispatch(*ctx, client, msg);

	LONGS_EQUAL(0, firstCalls);
	LONGS_EQUAL(1, secondCalls);
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());
}

/**
 * CommandDispatcher — OOM Safety (Strong Exception Guarantee)
 *
 * When inserting into _commands throws std::bad_alloc, registerCommand() must
 * delete the owned ACommand* and rethrow without leaking or corrupting the map.
 */

TEST_GROUP(CommandDispatcherOom)
{
	ClientRegistry*		clients;
	ReplyBuilder*		replyBuilder;
	SpySender*			sender;
	StubClock*			clock;
	CommandContext*		ctx;
	CommandDispatcher*	dispatcher;
	MessageParser		parser;

	void	setup()
	{
		clients = new ClientRegistry();
		replyBuilder = new ReplyBuilder("irc.ft.42");
		sender = new SpySender();
		clock = new StubClock(1700000000, "Mon Nov 30 2026");
		ctx = new CommandContext(*clients, *replyBuilder, *sender, *clock,
								"irc.ft.42", "secret", clock->nowFormatted());
		dispatcher = new CommandDispatcher();
	}

	void	teardown()
	{
		setCurrentNewAllocatorToDefault();
		delete dispatcher;
		delete ctx;
		delete clock;
		delete sender;
		delete replyBuilder;
		delete clients;
	}
};

TEST(CommandDispatcherOom, RegisterCommandDeletesCommandAndRethrowsOnOom)
{
	int					calls = 0;
	bool				destroyed = false;
	bool				threw = false;
	std::string			cmdName("OOMCMD");
	SpyCommand*			cmd = new SpyCommand(false, 0, calls, &destroyed);
	FailingNewAllocator	failingAlloc;

	try {
		ScopedNewAllocator	guard(&failingAlloc);
		dispatcher->registerCommand(cmdName, cmd);
	}
	catch (const std::bad_alloc&) {
		threw = true;
	}

	CHECK_TRUE(threw);
	CHECK_TRUE(destroyed);

	Client&	client = clients->create(4, "localhost");
	Message	msg;
	CHECK_TRUE(parser.parse("OOMCMD", msg));
	dispatcher->dispatch(*ctx, client, msg);

	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(
		":irc.ft.42 421 * OOMCMD :Unknown command\r\n",
		sender->sent[0].data.c_str());
}
