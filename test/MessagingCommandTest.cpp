#include "CppUTest/TestHarness.h"
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "CommandDispatcher.hpp"
#include "Message.hpp"
#include "MessageParser.hpp"
#include "MessagingCommands.hpp"
#include "ReplyBuilder.hpp"
#include "SpySender.hpp"
#include "StubClock.hpp"

TEST_GROUP(MessagingCommands)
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
		dispatcher->registerCommand("PRIVMSG", new PrivmsgCommand());
		dispatcher->registerCommand("NOTICE", new NoticeCommand());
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
		c.acceptPassword();
		clients->updateNick(c, nick);
		c.setUserInfo(nick, "Real Name");
		CHECK_TRUE(c.tryCompleteRegistration());
		return (c);
	}
};

/**
 * RFC 2812 3.3.1 — PRIVMSG Validation & Errors (Z / E)
 *
 * Parameters: <msgtarget> <text to be sent>
 * Numerics: 451 (CommandDispatcher), 411, 412, 401, 404
 * - Missing <msgtarget> returns 411 ERR_NORECIPIENT (not 461).
 * - Missing or empty <text to be sent> returns 412 ERR_NOTEXTTOSEND.
 */

TEST(MessagingCommands, PrivmsgRejectsUnregisteredMissingRecipientAndMissingText)
{
	Client&	guest = clients->create(4, "localhost");
	execLine(guest, "PRIVMSG bob :hello");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 451 * :You have not registered\r\n", sender->sent[0].data.c_str());

	Client&	alice = createRegisteredClient(5, "alice");
	sender->sent.clear();
	execLine(alice, "PRIVMSG");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 411 alice :No recipient given (PRIVMSG)\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "PRIVMSG bob");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 412 alice :No text to send\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "PRIVMSG bob :");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 412 alice :No text to send\r\n", sender->sent[0].data.c_str());
}

/**
 * RFC 2812 3.3.1 — PRIVMSG Direct User Messaging (O / E)
 */

TEST(MessagingCommands, PrivmsgDeliversToUserCaseInsensitivelyAndRejectsUnknownOrUnregistered)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "Bob");
	Client&	pending = clients->create(6, "localhost");
	clients->updateNick(pending, "pending");
	(void)bob;

	execLine(alice, "PRIVMSG bob :hello bob");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG Bob :hello bob\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "PRIVMSG ghost :hi");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(":irc.ft.42 401 alice ghost :No such nick/channel\r\n", sender->sent[0].data.c_str());

	// Unregistered nick is not yet routable and returns 401.
	sender->sent.clear();
	execLine(alice, "PRIVMSG pending :hi");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 401 alice pending :No such nick/channel\r\n", sender->sent[0].data.c_str());
}

/**
 * RFC 2812 3.3.1 — PRIVMSG Channel Broadcast (Excluding Sender) & 401/404 (O / M / E)
 */

TEST(MessagingCommands, PrivmsgBroadcastsToChannelExcludingSenderAndChecksMembership)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	Client&	charlie = createRegisteredClient(6, "charlie");
	Client&	outsider = createRegisteredClient(7, "outsider");
	bool	created = false;

	Channel&	chan = channels->getOrCreate("#42Gyeongsan", alice, created);

	// Solo member sending to channel receives no echo.
	execLine(alice, "PRIVMSG #42Gyeongsan :anyone here?");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());

	// Multi-member broadcast excludes sender and preserves canonical channel case.
	chan.addMember(bob.getFd(), false);
	chan.addMember(charlie.getFd(), false);
	execLine(alice, "PRIVMSG #42gyeongsan :hello everyone");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG #42Gyeongsan :hello everyone\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(6, sender->sent[1].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG #42Gyeongsan :hello everyone\r\n", sender->sent[1].data.c_str());

	// Non-existent channel returns 401; non-member returns 404.
	sender->sent.clear();
	execLine(outsider, "PRIVMSG #ghost :hi");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 401 outsider #ghost :No such nick/channel\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(outsider, "PRIVMSG #42gyeongsan :let me talk");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 404 outsider #42Gyeongsan :Cannot send to channel\r\n", sender->sent[0].data.c_str());
}

/**
 * RFC 2812 3.3.1 — PRIVMSG Multi-Target, Mixed Routing & Deduplication (M / B)
 */

TEST(MessagingCommands, PrivmsgRoutesMultipleTargetsDeduplicatesAndContinuesOnError)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	Client&	charlie = createRegisteredClient(6, "charlie");
	bool	created = false;

	Channel&	chan = channels->getOrCreate("#42Gyeongsan", alice, created);
	chan.addMember(bob.getFd(), false);
	(void)charlie;

	execLine(alice, "PRIVMSG #42Gyeongsan,charlie,#ghost,bob,BOB :broadcast");

	// 1) #42Gyeongsan -> bob(5), 2) charlie -> charlie(6), 3) #ghost -> 401 to alice(4),
	// 4) bob -> bob(5), 5) BOB -> deduplicated.
	UNSIGNED_LONGS_EQUAL(4, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG #42Gyeongsan :broadcast\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(6, sender->sent[1].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG charlie :broadcast\r\n", sender->sent[1].data.c_str());
	LONGS_EQUAL(4, sender->sent[2].fd);
	STRCMP_EQUAL(":irc.ft.42 401 alice #ghost :No such nick/channel\r\n", sender->sent[2].data.c_str());
	LONGS_EQUAL(5, sender->sent[3].fd);
	STRCMP_EQUAL(":alice!alice@localhost PRIVMSG bob :broadcast\r\n", sender->sent[3].data.c_str());
}

/**
 * RFC 2812 3.3.2 — NOTICE Routing & Strict Error Suppression (Z / O / M / E)
 *
 * Parameters: <msgtarget> <text>
 * Numerics: None — automatic replies MUST NEVER be sent in response to NOTICE.
 */

TEST(MessagingCommands, NoticeDeliversToUsersAndChannelsExcludingSender)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	Client&	charlie = createRegisteredClient(6, "charlie");
	bool	created = false;

	Channel&	chan = channels->getOrCreate("#42Gyeongsan", alice, created);
	chan.addMember(bob.getFd(), false);
	(void)charlie;

	execLine(alice, "NOTICE bob :ping");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost NOTICE bob :ping\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "NOTICE #42gyeongsan,charlie :announce");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	LONGS_EQUAL(5, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost NOTICE #42Gyeongsan :announce\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(6, sender->sent[1].fd);
	STRCMP_EQUAL(":alice!alice@localhost NOTICE charlie :announce\r\n", sender->sent[1].data.c_str());
}

TEST(MessagingCommands, NoticeNeverEmitsAnyErrorReplyUnderAnyFailureCondition)
{
	Client&	guest = clients->create(4, "localhost");
	Client&	alice = createRegisteredClient(5, "alice");
	Client&	bob = createRegisteredClient(6, "bob");
	bool	created = false;

	channels->getOrCreate("#42Gyeongsan", bob, created);

	// Unregistered, missing recipient, missing/empty text, unknown nick/chan, non-member channel.
	execLine(guest, "NOTICE alice :unregistered");
	execLine(alice, "NOTICE");
	execLine(alice, "NOTICE bob");
	execLine(alice, "NOTICE bob :");
	execLine(alice, "NOTICE ghost :nope");
	execLine(alice, "NOTICE #ghost :nope");
	execLine(alice, "NOTICE #42Gyeongsan :not a member");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());

	// Mixed multi-target: delivers only to valid target (bob) with zero error replies.
	execLine(alice, "NOTICE ghost,#42Gyeongsan,bob :still works");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	LONGS_EQUAL(6, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost NOTICE bob :still works\r\n", sender->sent[0].data.c_str());
}

/**
 * RFC 2812 2.3 — Relayed PRIVMSG / NOTICE 512-Byte Cap & UTF-8 Safety (IRC-70)
 */

TEST(MessagingCommands, PrivmsgAndNoticeCapRelayedLinesAt512BytesWithUtf8Safety)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	bool	created = false;

	Channel&	chan = channels->getOrCreate("#42Gyeongsan", alice, created);
	chan.addMember(bob.getFd(), false);

	// Relayed ":alice!alice@localhost PRIVMSG bob :" (36B) + "\r\n" (2B) = 38B overhead.
	const std::size_t	dmOverhead = 38;

	// Exact 511B and 512B relayed lines stay intact.
	execLine(alice, "PRIVMSG bob :" + std::string(511 - dmOverhead, 'a'));
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	UNSIGNED_LONGS_EQUAL(511, sender->sent[0].data.size());
	STRCMP_EQUAL("\r\n", sender->sent[0].data.substr(509).c_str());

	sender->sent.clear();
	execLine(alice, "PRIVMSG bob :" + std::string(512 - dmOverhead, 'b'));
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	UNSIGNED_LONGS_EQUAL(512, sender->sent[0].data.size());
	STRCMP_EQUAL("\r\n", sender->sent[0].data.substr(510).c_str());

	// Input is <= 510B ("PRIVMSG bob :" = 13B + 485B = 498B), but relayed prefix pushes
	// wire length over 512B -> server caps at 512B ending with CRLF.
	sender->sent.clear();
	execLine(alice, "PRIVMSG bob :" + std::string(485, 'c'));
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	UNSIGNED_LONGS_EQUAL(512, sender->sent[0].data.size());
	STRCMP_EQUAL("\r\n", sender->sent[0].data.substr(510).c_str());

	// Channel PRIVMSG and NOTICE with multi-byte Korean UTF-8 ('가' = 0xEA 0xB0 0x80):
	// never exceed 512B and never leave a split UTF-8 byte before CRLF.
	std::string	koreanBody;
	for (int i = 0; i < 160; ++i)
		koreanBody += "\xEA\xB0\x80"; // 480 bytes (< 510B incoming)

	sender->sent.clear();
	execLine(alice, "PRIVMSG #42Gyeongsan :" + koreanBody);
	execLine(alice, "NOTICE #42Gyeongsan :" + koreanBody);
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());

	for (std::size_t i = 0; i < sender->sent.size(); ++i) {
		const std::string&	wire = sender->sent[i].data;
		CHECK_TRUE(wire.size() <= 512);
		STRCMP_EQUAL("\r\n", wire.substr(wire.size() - 2).c_str());

		std::size_t	bodyStart = wire.find(" :");
		CHECK_TRUE(bodyStart != std::string::npos);
		std::string	body = wire.substr(bodyStart + 2, wire.size() - (bodyStart + 2) - 2);
		UNSIGNED_LONGS_EQUAL(0, body.size() % 3);
		for (std::size_t pos = 0; pos < body.size(); pos += 3) {
			STRCMP_EQUAL("\xEA\xB0\x80", body.substr(pos, 3).c_str());
		}
	}
}
