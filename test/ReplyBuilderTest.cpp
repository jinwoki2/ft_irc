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

static bool	isValidUtf8Sequence(const std::string& str)
{
	std::size_t	i = 0;

	while (i < str.size()) {
		unsigned char	c = static_cast<unsigned char>(str[i]);
		std::size_t		len = 1;

		if (c < 0x80)
			len = 1;
		else if ((c & 0xE0) == 0xC0)
			len = 2;
		else if ((c & 0xF0) == 0xE0)
			len = 3;
		else if ((c & 0xF8) == 0xF0)
			len = 4;
		else
			return (false);

		if (i + len > str.size())
			return (false);
		for (std::size_t j = 1; j < len; ++j) {
			if ((static_cast<unsigned char>(str[i + j]) & 0xC0) != 0x80)
				return (false);
		}
		i += len;
	}
	return (true);
}

/**
 * RFC 2812 2.3 — Outbound 512-Byte Cap & UTF-8 Boundary Safety (IRC-70)
 */

TEST(ReplyBuilder, CapsOutboundLinesAt512BytesWithoutSplittingUtf8)
{
	const ReplyBuilder			builder("irc.ft.42");
	std::vector<std::string>	params(1, "#42Gyeongsan");
	// ":alice!u@h PRIVMSG #42Gyeongsan :" (33 bytes) + "\r\n" (2 bytes) = 35 bytes overhead.
	const std::size_t			overhead = 35;

	// Exact 511B and 512B lines remain completely intact.
	std::string	line511 = builder.buildEvent("alice!u@h", "PRIVMSG", params,
											 std::string(511 - overhead, 'a'));
	UNSIGNED_LONGS_EQUAL(511, line511.size());
	STRCMP_EQUAL("\r\n", line511.substr(line511.size() - 2).c_str());

	std::string	line512 = builder.buildEvent("alice!u@h", "PRIVMSG", params,
											 std::string(512 - overhead, 'b'));
	UNSIGNED_LONGS_EQUAL(512, line512.size());
	STRCMP_EQUAL("\r\n", line512.substr(line512.size() - 2).c_str());

	// 513B+ ASCII payload is capped at exact 512 bytes ending with CRLF.
	std::string	lineOver = builder.buildEvent("alice!u@h", "PRIVMSG", params,
											  std::string(600, 'c'));
	UNSIGNED_LONGS_EQUAL(512, lineOver.size());
	STRCMP_EQUAL("\r\n", lineOver.substr(lineOver.size() - 2).c_str());

	// 3-byte UTF-8 Korean ('가' = 0xEA 0xB0 0x80) crossing byte 510 at all offsets.
	const std::string	ga("\xEA\xB0\x80");
	for (std::size_t pad = 0; pad < 3; ++pad) {
		std::string	text(pad, 'x');
		while (text.size() < 520)
			text += ga;
		std::string	utf8Line = builder.buildEvent("alice!u@h", "PRIVMSG", params, text);

		CHECK_TRUE(utf8Line.size() <= 512);
		CHECK_TRUE(utf8Line.size() >= 510);
		STRCMP_EQUAL("\r\n", utf8Line.substr(utf8Line.size() - 2).c_str());
		CHECK_TRUE(isValidUtf8Sequence(utf8Line));
	}

	// 4-byte UTF-8 emoji ('😀' = 0xF0 0x9F 0x98 0x80) crossing byte 510 at all offsets.
	const std::string	emoji("\xF0\x9F\x98\x80");
	for (std::size_t pad = 0; pad < 4; ++pad) {
		std::string	text(pad, 'y');
		while (text.size() < 520)
			text += emoji;
		std::string	emojiLine = builder.buildEvent("alice!u@h", "PRIVMSG", params, text);

		CHECK_TRUE(emojiLine.size() <= 512);
		CHECK_TRUE(emojiLine.size() >= 509);
		STRCMP_EQUAL("\r\n", emojiLine.substr(emojiLine.size() - 2).c_str());
		CHECK_TRUE(isValidUtf8Sequence(emojiLine));
	}

	// buildError() also enforces the 512-byte wire cap.
	std::string	errLine = builder.buildError(std::string(600, 'e'));
	UNSIGNED_LONGS_EQUAL(512, errLine.size());
	STRCMP_EQUAL("\r\n", errLine.substr(errLine.size() - 2).c_str());
}
