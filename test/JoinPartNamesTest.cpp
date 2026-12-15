#include "CppUTest/TestHarness.h"
#include <set>
#include <sstream>
#include "Channel.hpp"
#include "ChannelCommands.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "CommandContext.hpp"
#include "CommandDispatcher.hpp"
#include "Message.hpp"
#include "MessageParser.hpp"
#include "ReplyBuilder.hpp"
#include "SpySender.hpp"
#include "StubClock.hpp"

TEST_GROUP(JoinPartNames)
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
		dispatcher->registerCommand("JOIN", new JoinCommand());
		dispatcher->registerCommand("PART", new PartCommand());
		dispatcher->registerCommand("NAMES", new NamesCommand());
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
 * RFC 2812 3.2.1 — JOIN Validation & Error Handling (Z / E)
 *
 * Parameters: ( <channel> *( "," <channel> ) [ <key> *( "," <key> ) ] ) / "0"
 * Numerics: 461 (CommandDispatcher), 403, 471 (+l), 473 (+i), 475 (+k),
 *           332 (only if topic set; 331 omitted on JOIN), 353, 366
 *           (474/405/476/407/437 omitted in mandatory single-server scope)
 * - <channel> *( "," <channel> ): 1+ comma-separated channels (e.g. `JOIN #a`, `JOIN #a,#b`).
 * - [ <key> *( "," <key> ) ]: optional keys aligned 1:1 by position; empty slots preserved
 *   (e.g. `JOIN #a,#b,#c k1,,k3` maps #a->k1, #b->"", #c->k3).
 * - "0": leaves all currently joined channels (broadcasts PART to each and deletes empty ones).
 * - On successful JOIN, broadcasts JOIN to all channel members (including joiner), then sends
 *   optional 332 RPL_TOPIC, 353 RPL_NAMREPLY, and 366 RPL_ENDOFNAMES to the joining user.
 */

TEST(JoinPartNames, JoinRejectsUnregisteredMissingParamAndInvalidChannelName)
{
	Client&	guest = clients->create(4, "localhost");
	execLine(guest, "JOIN #42Gyeongsan");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 451 * :You have not registered\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	Client&	alice = createRegisteredClient(5, "alice");
	execLine(alice, "JOIN");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 461 alice JOIN :Not enough parameters\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(alice, "JOIN nohash,#");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 403 alice nohash :No such channel\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 403 alice # :No such channel\r\n", sender->sent[1].data.c_str());
	POINTERS_EQUAL(NULL, channels->find("nohash"));
}

/**
 * RFC 2812 3.2.1 — JOIN Creation, Case-Insensitive Join, Topic 332 & Names 353/366 (O / M)
 */

TEST(JoinPartNames, JoinCreatesChannelAsOperatorAndSendsNamesWithoutTopic)
{
	Client&	alice = createRegisteredClient(4, "alice");

	execLine(alice, "JOIN #42Gyeongsan");

	Channel*	chan = channels->find("#42Gyeongsan");
	CHECK_TRUE(chan != NULL);
	CHECK_TRUE(chan->isMember(4));
	CHECK_TRUE(chan->isOperator(4));

	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost JOIN #42Gyeongsan\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #42Gyeongsan :@alice\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice #42Gyeongsan :End of /NAMES list\r\n", sender->sent[2].data.c_str());
}

// Trailing comma exercises splitComma's start == str.size() boundary.
TEST(JoinPartNames, JoinTrailingCommaJoinsFirstAndRejectsEmptyChannel)
{
	Client& alice = createRegisteredClient(4, "alice");

	execLine(alice, "JOIN #a,");
	CHECK_TRUE(channels->find("#a") != NULL);
	POINTERS_EQUAL(NULL, channels->find(""));
	UNSIGNED_LONGS_EQUAL(4, sender->sent.size());
	STRCMP_EQUAL(":alice!alice@localhost JOIN #a\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #a :@alice\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice #a :End of /NAMES list\r\n", sender->sent[2].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 403 alice  :No such channel\r\n", sender->sent[3].data.c_str());
}

TEST(JoinPartNames, JoinExistingChannelCaseInsensitivelyBroadcastsAndSendsTopicAndNames)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");

	execLine(alice, "JOIN #42Gyeongsan");
	Channel*	chan = channels->find("#42Gyeongsan");
	CHECK_TRUE(chan != NULL);
	chan->setTopic("Welcome to 42Gyeongsan", alice.getPrefix(), 1700000000);
	
	sender->sent.clear();
	execLine(bob, "JOIN #42gyeongsan");

	CHECK_TRUE(chan->isMember(5));
	CHECK_FALSE(chan->isOperator(5));
	CHECK_TRUE(chan->isOperator(4));
	UNSIGNED_LONGS_EQUAL(5, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(":bob!bob@localhost JOIN #42Gyeongsan\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(5, sender->sent[1].fd);
	STRCMP_EQUAL(":bob!bob@localhost JOIN #42Gyeongsan\r\n", sender->sent[1].data.c_str());
	LONGS_EQUAL(5, sender->sent[2].fd);
	STRCMP_EQUAL(":irc.ft.42 332 bob #42Gyeongsan :Welcome to 42Gyeongsan\r\n", sender->sent[2].data.c_str());
	LONGS_EQUAL(5, sender->sent[3].fd);
	STRCMP_EQUAL(":irc.ft.42 353 bob = #42Gyeongsan :@alice bob\r\n", sender->sent[3].data.c_str());
	LONGS_EQUAL(5, sender->sent[4].fd);
	STRCMP_EQUAL(":irc.ft.42 366 bob #42Gyeongsan :End of /NAMES list\r\n", sender->sent[4].data.c_str());

	// Joining an already-joined channel is silently ignored.
	sender->sent.clear();
	execLine(bob, "JOIN #42Gyeongsan");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());
}

/**
 * RFC 2812 3.2.1 — JOIN Mode Restrictions (+i 473 / +k 475 / +l 471) (B / E)
 */

TEST(JoinPartNames, JoinEnforcesInviteOnlyKeyAndUserLimitErrors)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");

	execLine(alice, "JOIN #vip,#locked,#full");
	Channel*	vip = channels->find("#vip");
	Channel*	locked = channels->find("#locked");
	Channel*	full = channels->find("#full");
	CHECK_TRUE(vip != NULL && locked != NULL && full != NULL);

	vip->setInviteOnly(true);
	locked->setKey("s3cr3t");
	full->setUserLimit(1);
	sender->sent.clear();

	// +i: blocked until invited.
	execLine(bob, "JOIN #vip");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 473 bob #vip :Cannot join channel (+i)\r\n", sender->sent[0].data.c_str());

	vip->invite(bob.getFd());
	sender->sent.clear();
	execLine(bob, "JOIN #vip");
	CHECK_TRUE(vip->isMember(bob.getFd()));

	// +k: blocked on missing or wrong key, allowed on matching key.
	sender->sent.clear();
	execLine(bob, "JOIN #locked");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 475 bob #locked :Cannot join channel (+k)\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(bob, "JOIN #locked wrong");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 475 bob #locked :Cannot join channel (+k)\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(bob, "JOIN #locked s3cr3t");
	CHECK_TRUE(locked->isMember(bob.getFd()));

	// line 187: execLine(alice, "JOIN #vip,#locked,#full"); #full is already full
	// +l: blocked when at exact limit.
	sender->sent.clear();
	execLine(bob, "JOIN #full");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 471 bob #full :Cannot join channel (+l)\r\n", sender->sent[0].data.c_str());
	CHECK_FALSE(full->isMember(bob.getFd()));
}

/**
 * RFC 2812 3.2.1 — Multi-Channel/Key Alignment & JOIN 0 (M / B)
 */

TEST(JoinPartNames, JoinMultipleChannelsAndKeysPreservesEmptyKeyPositions)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");
	Client&	charlie = createRegisteredClient(6, "charlie");
	Client&	dave = createRegisteredClient(7, "dave");

	execLine(alice, "JOIN #a,#b,#c,#d");
	channels->find("#a")->setKey("k1");
	channels->find("#c")->setKey("k3");
	channels->find("#d")->setKey("k4");
	sender->sent.clear();

	execLine(bob, "JOIN #a,#b,#c,#d k1,,k3,wrong");

	CHECK_TRUE(channels->find("#a")->isMember(5));
	CHECK_TRUE(channels->find("#b")->isMember(5));
	CHECK_TRUE(channels->find("#c")->isMember(5));
	CHECK_FALSE(channels->find("#d")->isMember(5));
	STRCMP_EQUAL(
		":irc.ft.42 475 bob #d :Cannot join channel (+k)\r\n",
		sender->sent.back().data.c_str());

	// Fewer keys than channels: trailing channels receive empty key ("").
	sender->sent.clear();
	execLine(charlie, "JOIN #a,#b,#d k1");

	CHECK_TRUE(channels->find("#a")->isMember(6));
	CHECK_TRUE(channels->find("#b")->isMember(6));
	CHECK_FALSE(channels->find("#d")->isMember(6));
	STRCMP_EQUAL(
		":irc.ft.42 475 charlie #d :Cannot join channel (+k)\r\n",
		sender->sent.back().data.c_str());

	// Leading empty key slot: ",k3" aligns #b->"" and #c->"k3".
	sender->sent.clear();
	execLine(dave, "JOIN #b,#c ,k3");

	CHECK_TRUE(channels->find("#b")->isMember(7));
	CHECK_TRUE(channels->find("#c")->isMember(7));
}

TEST(JoinPartNames, JoinZeroPartsAllChannelsAndDeletesEmptyOnes)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");

	execLine(alice, "JOIN #shared,#solo");
	execLine(bob, "JOIN #shared");
	sender->sent.clear();

	execLine(alice, "JOIN 0");

	POINTERS_EQUAL(NULL, channels->find("#solo"));
	Channel*	shared = channels->find("#shared");
	CHECK_TRUE(shared != NULL);
	CHECK_FALSE(shared->isMember(4));
	CHECK_TRUE(shared->isMember(5));

	// #shared PART sent to alice(4) and bob(5); #solo PART sent to alice(4).
	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(":alice!alice@localhost PART #shared\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(5, sender->sent[1].fd);
	STRCMP_EQUAL(":alice!alice@localhost PART #shared\r\n", sender->sent[1].data.c_str());
	LONGS_EQUAL(4, sender->sent[2].fd);
	STRCMP_EQUAL(":alice!alice@localhost PART #solo\r\n", sender->sent[2].data.c_str());

	// JOIN 0 when already in zero channels is a safe no-op.
	sender->sent.clear();
	execLine(alice, "JOIN 0");
	UNSIGNED_LONGS_EQUAL(0, sender->sent.size());
}

/**
 * RFC 2812 3.2.2 — PART Errors, Multi-Channel & Empty Cleanup (Z / O / M / E)
 *
 * Parameters: <channel> *( "," <channel> ) [ <Part Message> ]
 * Numerics: 461 (CommandDispatcher), 403, 442
 * - <channel> *( "," <channel> ): 1+ comma-separated channels (e.g. `PART #a`, `PART #a,#b`).
 *   Space separates param 0 from [ <Part Message> ] (e.g. `PART #a #b` treats "#b" as reason).
 * - [ <Part Message> ]: optional trailing reason (e.g. `PART #a,#b :going home`).
 */

TEST(JoinPartNames, PartRejectsUnregisteredMissingParamUnknownAndNotOnChannel)
{
	Client&	guest = clients->create(4, "localhost");
	execLine(guest, "PART #42Gyeongsan");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 451 * :You have not registered\r\n", sender->sent[0].data.c_str());

	Client&	alice = createRegisteredClient(5, "alice");
	Client&	bob = createRegisteredClient(6, "bob");
	execLine(alice, "JOIN #42Gyeongsan");
	sender->sent.clear();

	execLine(bob, "PART");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 461 bob PART :Not enough parameters\r\n", sender->sent[0].data.c_str());

	sender->sent.clear();
	execLine(bob, "PART #ghost,#42gyeongsan");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 403 bob #ghost :No such channel\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 442 bob #42Gyeongsan :You're not on that channel\r\n", sender->sent[1].data.c_str());
}

TEST(JoinPartNames, PartBroadcastsWithAndWithoutReasonAndDeletesEmptyChannels)
{
	Client&	alice = createRegisteredClient(4, "alice");
	Client&	bob = createRegisteredClient(5, "bob");

	execLine(alice, "JOIN #42Gyeongsan,#solo");
	execLine(bob, "JOIN #42Gyeongsan");
	sender->sent.clear();

	// PART without reason broadcasts to both members and keeps non-empty channel.
	execLine(bob, "PART #42Gyeongsan");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	LONGS_EQUAL(4, sender->sent[0].fd);
	STRCMP_EQUAL(":bob!bob@localhost PART #42Gyeongsan\r\n", sender->sent[0].data.c_str());
	LONGS_EQUAL(5, sender->sent[1].fd);
	STRCMP_EQUAL(":bob!bob@localhost PART #42Gyeongsan\r\n", sender->sent[1].data.c_str());
	CHECK_TRUE(channels->find("#42Gyeongsan") != NULL);
	CHECK_FALSE(channels->find("#42Gyeongsan")->isMember(5));

	// Multi-channel PART with reason cleans up empty channels and reports missing ones.
	sender->sent.clear();
	execLine(alice, "PART #42Gyeongsan,#ghost,#solo :going home");
	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	STRCMP_EQUAL(":alice!alice@localhost PART #42Gyeongsan :going home\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 403 alice #ghost :No such channel\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":alice!alice@localhost PART #solo :going home\r\n", sender->sent[2].data.c_str());
	POINTERS_EQUAL(NULL, channels->find("#42Gyeongsan"));
	POINTERS_EQUAL(NULL, channels->find("#solo"));

	// Space is NOT a channel separator: `PART #a #b` treats "#b" as <Part Message>.
	execLine(alice, "JOIN #a,#b");
	sender->sent.clear();
	execLine(alice, "PART #a #b");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":alice!alice@localhost PART #a :#b\r\n", sender->sent[0].data.c_str());
	POINTERS_EQUAL(NULL, channels->find("#a"));
	CHECK_TRUE(channels->find("#b") != NULL);
}

/**
 * RFC 2812 3.2.5 — NAMES Specific, Missing & All-Channel Listing (Z / O / M)
 *
 * Parameters: [ <channel> *( "," <channel> ) [ <target> ] ]
 * Numerics: 353, 366 (402 N/A on single server)
 * - [ ... ]: optional; omitting params (e.g. `NAMES`) lists all channels + 366 "*".
 * - *( "," <channel> ): 0+ additional comma-separated channels (e.g. `NAMES #a`, `NAMES #a,#b,#c`).
 * - [ <target> ]: optional target server (e.g. `NAMES #a,#b server2`; unused in single-server ft_irc).
 */

TEST(JoinPartNames, NamesListsSpecifiedChannelsMissingChannelsAndAllChannels)
{
	Client&	guest = clients->create(4, "localhost");
	execLine(guest, "NAMES");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 451 * :You have not registered\r\n", sender->sent[0].data.c_str());

	Client&	alice = createRegisteredClient(5, "alice");
	Client&	bob = createRegisteredClient(6, "bob");

	// Empty server: no-arg NAMES returns only 366 "*" (wildcard for full-server listing).
	// "End of /NAMES list" follows common ircd convention (RFC 2812 5.1 prose: "End of NAMES list").
	sender->sent.clear();
	execLine(alice, "NAMES");
	UNSIGNED_LONGS_EQUAL(1, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 366 alice * :End of /NAMES list\r\n", sender->sent[0].data.c_str());

	execLine(alice, "JOIN #alpha");
	execLine(bob, "JOIN #alpha,#beta");
	sender->sent.clear();

	// Specific channels: existing sends 353 ("=" public) + 366, missing sends 366 only.
	execLine(alice, "NAMES #ALPHA,#ghost");
	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #alpha :@alice bob\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice #alpha :End of /NAMES list\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice #ghost :End of /NAMES list\r\n", sender->sent[2].data.c_str());

	// Optional <target> server param is ignored on single server.
	sender->sent.clear();
	execLine(alice, "NAMES #alpha server2");
	UNSIGNED_LONGS_EQUAL(2, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #alpha :@alice bob\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice #alpha :End of /NAMES list\r\n", sender->sent[1].data.c_str());

	// No-arg NAMES: 353 for every channel followed by a single 366 *.
	sender->sent.clear();
	execLine(alice, "NAMES");
	UNSIGNED_LONGS_EQUAL(3, sender->sent.size());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #alpha :@alice bob\r\n", sender->sent[0].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 353 alice = #beta :@bob\r\n", sender->sent[1].data.c_str());
	STRCMP_EQUAL(":irc.ft.42 366 alice * :End of /NAMES list\r\n", sender->sent[2].data.c_str());
}

/**
 * RFC 2812 2.3 & 5.1 — Multi-Line 353 RPL_NAMREPLY Splitting (IRC-70)
 */

TEST(JoinPartNames, JoinAndNamesSplitLongMemberListAcrossMultiple353Replies)
{
	// Create 60 members (user00000..user00059 -> 9-char nicks, ~600B total list).
	std::vector<Client*>	users;
	for (int i = 0; i < 60; ++i) {
		std::ostringstream	oss;
		oss << "user000";
		if (i < 10)
			oss << "0";
		oss << i;
		Client&	c = createRegisteredClient(10 + i, oss.str());
		users.push_back(&c);
		execLine(c, "JOIN #42Gyeongsan");
	}

	Channel*	chan = channels->find("#42Gyeongsan");
	CHECK_TRUE(chan != NULL);
	chan->setOperator(users[15]->getFd(), true);
	chan->setOperator(users[30]->getFd(), true);
	chan->setOperator(users[45]->getFd(), true);

	// 1) NAMES #42Gyeongsan splits into multiple 353 replies (each <= 512B) + single 366.
	sender->sent.clear();
	execLine(*users[0], "NAMES #42Gyeongsan");

	std::size_t				count353 = 0;
	std::size_t				count366 = 0;
	std::set<std::string>	seenEntries;
	const std::string		expectedPrefix = ":irc.ft.42 353 user00000 = #42Gyeongsan :";

	for (std::size_t i = 0; i < sender->sent.size(); ++i) {
		const std::string&	wire = sender->sent[i].data;
		CHECK_TRUE(wire.size() <= 512);
		STRCMP_EQUAL("\r\n", wire.substr(wire.size() - 2).c_str());

		if (wire.find(" 353 ") != std::string::npos) {
			++count353;
			UNSIGNED_LONGS_EQUAL(0, wire.find(expectedPrefix));
			std::string			list = wire.substr(expectedPrefix.size(),
												   wire.size() - expectedPrefix.size() - 2);
			std::istringstream	iss(list);
			std::string			token;
			while (iss >> token) {
				CHECK_TRUE(seenEntries.insert(token).second); // no duplicates
			}
		}
		else if (wire.find(" 366 ") != std::string::npos) {
			++count366;
			UNSIGNED_LONGS_EQUAL(sender->sent.size() - 1, i); // 366 is last
		}
		else {
			FAIL("Unexpected reply line in NAMES output");
		}
	}

	CHECK_TRUE(count353 >= 2);
	UNSIGNED_LONGS_EQUAL(1, count366);
	UNSIGNED_LONGS_EQUAL(60, seenEntries.size());
	CHECK_TRUE(seenEntries.count("@user00000") == 1);
	CHECK_TRUE(seenEntries.count("@user00015") == 1);
	CHECK_TRUE(seenEntries.count("@user00030") == 1);
	CHECK_TRUE(seenEntries.count("@user00045") == 1);
	CHECK_TRUE(seenEntries.count("user00059") == 1);

	// 2) 61st user JOINing #42Gyeongsan also receives split 353 lines <= 512B + single 366.
	Client&	latecomer = createRegisteredClient(80, "latecomer");
	sender->sent.clear();
	execLine(latecomer, "JOIN #42Gyeongsan");

	std::size_t				join353 = 0;
	std::size_t				join366 = 0;
	std::set<std::string>	joinSeen;
	const std::string		joinPrefix = ":irc.ft.42 353 latecomer = #42Gyeongsan :";

	for (std::size_t i = 0; i < sender->sent.size(); ++i) {
		if (sender->sent[i].fd != 80)
			continue;
		const std::string&	wire = sender->sent[i].data;
		CHECK_TRUE(wire.size() <= 512);
		STRCMP_EQUAL("\r\n", wire.substr(wire.size() - 2).c_str());

		if (wire.find(" 353 ") != std::string::npos) {
			++join353;
			UNSIGNED_LONGS_EQUAL(0, wire.find(joinPrefix));
			std::string			list = wire.substr(joinPrefix.size(),
												   wire.size() - joinPrefix.size() - 2);
			std::istringstream	iss(list);
			std::string			token;
			while (iss >> token) {
				CHECK_TRUE(joinSeen.insert(token).second);
			}
		}
		else if (wire.find(" 366 ") != std::string::npos) {
			++join366;
		}
	}

	CHECK_TRUE(join353 >= 2);
	UNSIGNED_LONGS_EQUAL(1, join366);
	UNSIGNED_LONGS_EQUAL(61, joinSeen.size());
	CHECK_TRUE(joinSeen.count("@user00000") == 1);
	CHECK_TRUE(joinSeen.count("latecomer") == 1);
}
