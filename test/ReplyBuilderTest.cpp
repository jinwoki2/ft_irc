#include <string>
#include <vector>
#include "CppUTest/TestHarness.h"
#include "Client.hpp"
#include "NumericCode.hpp"
#include "ReplyBuilder.hpp"

TEST_GROUP(ReplyBuilder)
{
	void	setup() {}
	void	teardown() {}
};

/**
 * RFC 2812 2.4 — Numeric Replies (Z/B: 3-digit zero-padding & empty target '*')
 *
 * message    =  ":" servername SPACE 3digit SPACE target [ params ] [ ":" trailing ] crlf
 *                                    ^^^^^^       ^^^^^^
 * Numeric replies are always 3 digits (e.g., 1 -> "001").
 * When the client has no nickname yet, target defaults to "*".
 */

TEST(ReplyBuilder, BuildNumericPadsCodeToThreeDigitsAndUsesStarForEmptyTarget)
{
	const ReplyBuilder			builder("irc.ft.42");
	std::vector<std::string>	noParams;

	STRCMP_EQUAL(
		":irc.ft.42 001 alice :Welcome\r\n",
		builder.buildNumeric("alice", RPL_WELCOME, noParams, "Welcome").c_str());

	STRCMP_EQUAL(
		":irc.ft.42 451 * :You have not registered\r\n",
		builder.buildNumeric("", ERR_NOTREGISTERED, noParams, "You have not registered").c_str());
}

/**
 * RFC 2812 2.4 — Numeric Replies (O/M: Middle Params & Optional Trailing)
 */

TEST(ReplyBuilder, BuildNumericIncludesMiddleParamsAndOptionalTrailing)
{
	const ReplyBuilder			builder("irc.ft.42");
	std::vector<std::string>	params;

	params.push_back("#42");
	STRCMP_EQUAL(
		":irc.ft.42 332 alice #42 :Welcome to 42\r\n",
		builder.buildNumeric("alice", RPL_TOPIC, params, "Welcome to 42").c_str());

	params.push_back("+it");
	STRCMP_EQUAL(
		":irc.ft.42 324 alice #42 +it\r\n",
		builder.buildNumeric("alice", RPL_CHANNELMODEIS, params, "").c_str());
}

/**
 * RFC 2812 5.1 — Command Responses 001-004 (Welcome Burst)
 *
 * 001 RPL_WELCOME  : "Welcome to the Internet Relay Network <nick>!<user>@<host>"
 * 002 RPL_YOURHOST : "Your host is <servername>, running version <ver>"
 * 003 RPL_CREATED  : "This server was created <date>"
 * 004 RPL_MYINFO   : "<servername> <version> <available user modes> <available channel modes>"
 */

TEST(ReplyBuilder, BuildWelcomeProducesFourRfcWelcomeLines)
{
	const ReplyBuilder	builder("irc.ft.42");
	Client				client(4, "127.0.0.1");

	client.setNickname("alice");
	client.setUserInfo("aliceuser", "Alice Smith");

	std::vector<std::string>	lines = builder.buildWelcome(client, "Mon Nov 30 2026");

	UNSIGNED_LONGS_EQUAL(4, lines.size());
	STRCMP_EQUAL(
		":irc.ft.42 001 alice :Welcome to the Internet Relay Network alice!aliceuser@127.0.0.1\r\n",
		lines[0].c_str());
	STRCMP_EQUAL(
		":irc.ft.42 002 alice :Your host is irc.ft.42, running version 1.0\r\n",
		lines[1].c_str());
	STRCMP_EQUAL(
		":irc.ft.42 003 alice :This server was created Mon Nov 30 2026\r\n",
		lines[2].c_str());
	STRCMP_EQUAL(
		":irc.ft.42 004 alice irc.ft.42 1.0 o itkol\r\n",
		lines[3].c_str());
}

/**
 * RFC 2812 2.3.1 — Event / Broadcast Messages
 *
 * message    =  ":" prefix SPACE command [ params ] [ ":" trailing ] crlf
 */

TEST(ReplyBuilder, BuildEventFormatsWithAndWithoutTrailing)
{
	const ReplyBuilder			builder("irc.ft.42");
	std::vector<std::string>	params;

	params.push_back("#42");
	STRCMP_EQUAL(
		":alice!u@h PRIVMSG #42 :hello world\r\n",
		builder.buildEvent("alice!u@h", "PRIVMSG", params, "hello world").c_str());

	STRCMP_EQUAL(
		":alice!u@h JOIN #42\r\n",
		builder.buildEvent("alice!u@h", "JOIN", params, "").c_str());

	params.push_back("bob");
	STRCMP_EQUAL(
		":alice!u@h KICK #42 bob :bye\r\n",
		builder.buildEvent("alice!u@h", "KICK", params, "bye").c_str());
}

/**
 * RFC 2812 3.7.4 — Error Message
 *
 * Command: ERROR
 * Parameters: <error message>
 */

TEST(ReplyBuilder, BuildErrorFormatsClosingLinkMessage)
{
	const ReplyBuilder	builder("irc.ft.42");

	STRCMP_EQUAL(
		"ERROR :Closing Link: localhost (Client exited)\r\n",
		builder.buildError("Closing Link: localhost (Client exited)").c_str());
}
