#include "CppUTest/TestHarness.h"
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "CommandDispatcher.hpp"
#include "ConnectionCommands.hpp"
#include "FailingNewAllocator.hpp"
#include "Message.hpp"
#include "MessageParser.hpp"
#include "ReplyBuilder.hpp"
#include "SpySender.hpp"
#include "StubClock.hpp"

TEST_GROUP(ConnectionCommands)
{
	ClientRegistry*		clients;
	ChannelRegistry*	channels;
	ReplyBuilder*		replyBuilder;
	SpySender*			sender;
	StubClock*			clock;
	CommandContext*		ctx;
	CommandDispatcher*	dispatcher;
	MessageParser		parser;

	void	setup()
	{
		clients = new ClientRegistry();
		channels = new ChannelRegistry();
		replyBuilder = new ReplyBuilder("irc.ft.42");
		sender = new SpySender();
		clock = new StubClock(1700000000, "Mon Nov 30 2026");
		ctx = new CommandContext(
			*clients, *replyBuilder, *sender, *clock,
			"irc.ft.42", "secret", clock->nowFormatted(), channels);
		dispatcher = new CommandDispatcher();
		dispatcher->registerCommand("PASS", new PassCommand());
		dispatcher->registerCommand("NICK", new NickCommand());
		dispatcher->registerCommand("USER", new UserCommand());
		dispatcher->registerCommand("CAP", new CapCommand());
		dispatcher->registerCommand("PING", new PingCommand());
		dispatcher->registerCommand("PONG", new PongCommand());
		dispatcher->registerCommand("QUIT", new QuitCommand());
	}

	void	teardown()
	{
		delete dispatcher;
		delete ctx;
		delete clock;
		delete sender;
		delete replyBuilder;
		delete channels;
		delete clients;
	}

	void	execLine(Client& client, const std::string& line)
	{
		Message	msg;
		CHECK_TRUE(parser.parse(line, msg));
		dispatcher->dispatch(*ctx, client, msg);
	}

	Client&	createRegisteredClient(int fd, const std::string& nick)
	{
		Client&	c = clients->create(fd, "localhost");
		execLine(c, "PASS secret");
		execLine(c, "NICK " + nick);
		execLine(c, "USER " + nick + " 0 * :Real Name");
		CHECK_TRUE(c.isRegistered());
		sender->sent.clear();
		return (c);
	}
};

/**
 * RFC 2812 3.1.1 — PASS Command
 */

TEST(ConnectionCommands, PassRejectsWrongPasswordAndReregistration)
{
	Client&	c = clients->create(4, "localhost");

	execLine(c, "PASS");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 461 * PASS :Not enough parameters\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(c, "PASS wrong");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 464 * :Password incorrect\r\n", sender->sent[0].data.c_str());

	Client&	reg = createRegisteredClient(5, "alice");
	execLine(reg, "PASS secret");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 462 alice :You may not reregister\r\n", sender->sent[0].data.c_str());
}

/**
 * RFC 2812 3.1.2 — NICK Command (431 / 432 / 433 / Change Broadcast)
 */

TEST(ConnectionCommands, NickValidatesMissingFormatAndCaseInsensitiveCollision)
{
	Client&	alice = createRegisteredClient(4, "Alice[\\]");
	(void)alice; // alice is an unused variable but we need it at line 113-116.
	Client&	guest = clients->create(5, "localhost");

	execLine(guest, "NICK");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 431 * :No nickname given\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(guest, "NICK 0invalid");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 432 * 0invalid :Erroneus nickname\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(guest, "NICK alice{|}");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 433 * alice{|} :Nickname is already in use\r\n", sender->sent[0].data.c_str());
}

TEST(ConnectionCommands, NickChangeAfterRegistrationUpdatesIndexAndBroadcasts)
{
	Client&	alice = createRegisteredClient(4, "Alice");

	execLine(alice, "NICK ALiCE");
	STRCMP_EQUAL("ALiCE", alice.getNickname().c_str());
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":Alice!Alice@localhost NICK :ALiCE\r\n", sender->sent[0].data.c_str());

	execLine(alice, "NICK Bob");
	STRCMP_EQUAL("Bob", alice.getNickname().c_str());
	CHECK_FALSE(clients->isNickInUse("alice"));
	CHECK_TRUE(clients->isNickInUse("bob"));
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	STRCMP_EQUAL(":ALiCE!Alice@localhost NICK :Bob\r\n", sender->sent[1].data.c_str());
}

/**
 * RFC 2812 3.1.3 — USER Command & Full Welcome Burst (001-004)
 */

TEST(ConnectionCommands, PassNickUserCompletesRegistrationAndSendsWelcomeBurst)
{
	Client&	c = clients->create(4, "localhost");

	execLine(c, "USER onlytwo params");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 461 * USER :Not enough parameters\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(c, "PASS secret");
	execLine(c, "NICK alice");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());
	CHECK_FALSE(c.isRegistered());

	execLine(c, "USER aliceuser 0 * :Alice Smith");
	CHECK_TRUE(c.isRegistered());
	UNSIGNED_LONGS_EQUAL(4, sender->sent.size());
	STRCMP_EQUAL(
		":irc.ft.42 001 alice :Welcome to the Internet Relay Network alice!aliceuser@localhost\r\n",
		sender->sent[0].data.c_str());
	STRCMP_EQUAL(
		":irc.ft.42 002 alice :Your host is irc.ft.42, running version 1.0\r\n",
		sender->sent[1].data.c_str());
	STRCMP_EQUAL(
		":irc.ft.42 003 alice :This server was created Mon Nov 30 2026\r\n",
		sender->sent[2].data.c_str());
	STRCMP_EQUAL(
		":irc.ft.42 004 alice irc.ft.42 1.0 o itkol\r\n",
		sender->sent[3].data.c_str());

	sender->sent.clear();
	execLine(c, "USER again 0 * :Alice");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 462 alice :You may not reregister\r\n", sender->sent[0].data.c_str());
}

/**
 * IRCv3 CAP — LS Defers Registration, END Completes Welcome
 */

TEST(ConnectionCommands, CapLsDefersRegistrationUntilCapEnd)
{
	Client&	c = clients->create(4, "localhost");

	execLine(c, "CAP LS 302");
	CHECK_TRUE(c.isCapNegotiating());
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 CAP * LS :\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(c, "PASS secret");
	execLine(c, "NICK alice");
	execLine(c, "USER alice 0 * :Alice");
	CHECK_FALSE(c.isRegistered());
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());

	execLine(c, "CAP REQ :multi-prefix");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 CAP alice NAK :multi-prefix\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(c, "CAP END");
	CHECK_FALSE(c.isCapNegotiating());
	CHECK_TRUE(c.isRegistered());
	UNSIGNED_LONGS_EQUAL(4, sender->sent.size());
}

/**
 * RFC 2812 3.7.2 / 3.7.3 — PING & PONG
 */

TEST(ConnectionCommands, PingRepliesPongAndRejectsMissingOriginOrUnregistered)
{
	Client&	guest = clients->create(4, "localhost");
	execLine(guest, "PING token");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 451 * :You have not registered\r\n", sender->sent[0].data.c_str());

	Client&	alice = createRegisteredClient(5, "alice");
	execLine(alice, "PING");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 409 alice :No origin specified\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "PING 12345");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 PONG irc.ft.42 :12345\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "PONG 12345");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());
}

/**
 * RFC 2812 3.1.7 — QUIT (ERROR + close(fd) + immediate Client cleanup)
 */

TEST(ConnectionCommands, QuitSendsErrorClosesFdAndImmediatelyRemovesClient)
{
	Client&	alice = createRegisteredClient(4, "alice");

	execLine(alice, "QUIT :leaving now");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(
		"ERROR :Closing Link: localhost (leaving now)\r\n",
		sender->sent[0].data.c_str());
	UNSIGNED_LONGS_EQUAL(1, sender->closed.size());
	LONGS_EQUAL(4, sender->closed[0]);
	POINTERS_EQUAL(NULL, clients->findByFd(4));
	POINTERS_EQUAL(NULL, clients->findByNick("alice"));
}

TEST(ConnectionCommands, QuitWithoutReasonUsesDefaultMessageAndWorksPreRegistration)
{
	Client&	guest = clients->create(7, "10.0.0.1");

	execLine(guest, "QUIT");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(
		"ERROR :Closing Link: 10.0.0.1 (Client Quit)\r\n",
		sender->sent[0].data.c_str());
	UNSIGNED_LONGS_EQUAL(1, sender->closed.size());
	LONGS_EQUAL(7, sender->closed[0]);
	POINTERS_EQUAL(NULL, clients->findByFd(7));
}

/**
 * CommandContext & Channel Integration — Broadcast Deduplication & QUIT Cleanup
 */

TEST(ConnectionCommands, BroadcastChannelExcludesSpecifiedFdAndBroadcastPeersDeduplicates)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	Client&	charlie = createRegisteredClient(6, "charlie");
	bool	created = false;

	// ch1 = {alice, bob}, ch2 = {alice, bob, charlie}, and both channels op is alice.
	Channel&	ch1 = channels->getOrCreate("#one", alice, created);
	Channel&	ch2 = channels->getOrCreate("#two", alice, created);
	ch1.addMember(bob.getFd(), false);
	ch2.addMember(bob.getFd(), false);
	ch2.addMember(charlie.getFd(), false);

	// broadcastChannel sends to all members except excluded fd.
	ctx->broadcastChannel(ch2, ":test PRIVMSG #two :hi\r\n", alice.getFd());
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	LONGS_EQUAL(6, sender->sent[1].fd);
	STRCMP_EQUAL(":test PRIVMSG #two :hi\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":test PRIVMSG #two :hi\r\n", sender->sent[1].data.c_str());

	// NICK via broadcastPeers sends once to self and once to bob (despite 2 shared channels) + charlie.
	sender->sent.clear();
	execLine(alice, "NICK alice2");
	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	LONGS_EQUAL(5, sender->sent[1].fd);
	LONGS_EQUAL(6, sender->sent[2].fd);
	STRCMP_EQUAL(":alice!alice@localhost NICK :alice2\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":alice!alice@localhost NICK :alice2\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":alice!alice@localhost NICK :alice2\r\n", sender->sent[2].data.c_str());
}

TEST(ConnectionCommands, QuitBroadcastsOnceToSharedPeersAndRemovesFromAllChannels)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	bool	created = false;

	// shared1 = {alice, bob}, shared2 = {alice, bob}, #solo = {alice}.
	Channel&	shared1 = channels->getOrCreate("#shared1", alice, created);
	Channel&	shared2 = channels->getOrCreate("#shared2", alice, created);
	shared1.addMember(bob.getFd(), false);
	shared2.addMember(bob.getFd(), false);
	channels->getOrCreate("#solo", alice, created);

	execLine(alice, "QUIT :bye");

	// bob gets QUIT exactly once (not duplicated across #shared1/#shared2), alice gets ERROR.
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	LONGS_EQUAL(4, sender->sent[1].fd);
	STRCMP_EQUAL(":alice!alice@localhost QUIT :bye\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL("ERROR :Closing Link: localhost (bye)\r\n", sender->sent[1].data.c_str());

	// #solo was deleted when alice left; #shared1/#shared2 no longer contain alice.
	POINTERS_EQUAL(NULL, channels->find("#solo"));
	CHECK_FALSE(shared1.isMember(4));
	CHECK_FALSE(shared2.isMember(4));
	POINTERS_EQUAL(NULL, clients->findByFd(4));
	UNSIGNED_LONGS_EQUAL(1, sender->closed.size());
	LONGS_EQUAL(4, sender->closed[0]);
}

/**
 * QuitCommand — OOM Safety (IRC-69)
 *
 * Even if QUIT peer broadcast / ERROR formatting fails with std::bad_alloc,
 * QuitCommand must still close the fd and purge all channel/client state.
 */

TEST_GROUP(ConnectionCommandsOom)
{
	void	setup() {}
	void	teardown()
	{
		setCurrentNewAllocatorToDefault();
	}
};

TEST(ConnectionCommandsOom, QuitCommandCleansAllStateEvenWhenNotificationsOom)
{
	MessageParser	parser;
	Message			quitMsg;
	QuitCommand		quitCmd;

	CHECK_TRUE(parser.parse("QUIT :leaving with a long reason exceeding sso buffer", quitMsg));

	for (int failAfter = 0; failAfter < 15; ++failAfter) {
		FailingNewAllocator	failingAlloc(failAfter);
		ClientRegistry		localClients;
		ChannelRegistry		localChannels;
		ReplyBuilder		localReplies("irc.ft.42");
		SpySender			localSender;
		StubClock			localClock(1700000000, "Mon Nov 30 2026");
		CommandContext		localCtx(localClients, localReplies, localSender,
									 localClock, "irc.ft.42", "secret",
									 "Mon Nov 30 2026", &localChannels);

		// Pre-reserve closed vector to mirror real Server::close() (nothrow flag set).
		localSender.closed.reserve(4);

		Client&	alice = localClients.create(4, "localhost");
		alice.acceptPassword();
		localClients.updateNick(alice, "alice");
		alice.setUserInfo("alice", "Alice");
		CHECK_TRUE(alice.tryCompleteRegistration());

		Client&	bob = localClients.create(5, "localhost");
		bob.acceptPassword();
		localClients.updateNick(bob, "bob");
		bob.setUserInfo("bob", "Bob");
		CHECK_TRUE(bob.tryCompleteRegistration());

		bool		created = false;
		Channel&	shared = localChannels.getOrCreate("#shared", alice, created);
		shared.addMember(bob.getFd(), false);
		localChannels.getOrCreate("#solo", alice, created);
		Channel&	vip = localChannels.getOrCreate("#vip", bob, created);
		vip.setInviteOnly(true);
		vip.invite(alice.getFd());

		{
			ScopedNewAllocator	guard(&failingAlloc);
			quitCmd.execute(localCtx, alice, quitMsg);
		}

		// Cleanup and close must ALWAYS complete even when notifications OOM.
		UNSIGNED_LONGS_EQUAL(1, localSender.closed.size());
		LONGS_EQUAL(4, localSender.closed[0]);
		POINTERS_EQUAL(NULL, localClients.findByFd(4));
		POINTERS_EQUAL(NULL, localClients.findByNick("alice"));
		CHECK_FALSE(localClients.isNickInUse("alice"));
		POINTERS_EQUAL(NULL, localChannels.find("#solo"));
		CHECK_TRUE(localChannels.find("#shared") != NULL);
		CHECK_FALSE(shared.isMember(4));
		CHECK_FALSE(shared.isOperator(4));
		CHECK_TRUE(shared.isMember(5));
		CHECK_FALSE(vip.isInvited(4));
	}
}
