#include "CppUTest/TestHarness.h"
#include "Message.hpp"
#include "MessageParser.hpp"

TEST_GROUP(MessageParser)
{
	MessageParser	parser;
	Message			msg;

	void	setup() {}
	void	teardown() {}
};

/**
 * RFC 2812 2.3.1 — Empty / Space-only Line (Z: Zero)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                    ^^^^^^^
 * "Empty lines are silently ignored." (command is required)
 */

TEST(MessageParser, ParseReturnsFalseOnEmptyOrSpaceOnlyLine)
{
	CHECK_FALSE(parser.parse("", msg));
	CHECK_FALSE(parser.parse(" ", msg));
	CHECK_FALSE(parser.parse("   ", msg));
}

/**
 * RFC 2812 2.3.1 — Single Command Only (O: One)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                    ^^^^^^^
 * command    =  1*letter / 3digit
 */

TEST(MessageParser, ParseSingleAlphabeticCommand)
{
	CHECK_TRUE(parser.parse("PING", msg));
	STRCMP_EQUAL("", msg.getPrefix().c_str());
	STRCMP_EQUAL("PING", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());
}

/**
 * RFC 2812 2.3.1 — Command Case Normalization
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                    ^^^^^^^
 * command    =  1*letter / 3digit
 * letter     =  %x41-5A / %x61-7A   ; A-Z / a-z (commands are case-insensitive)
 */

TEST(MessageParser, ParseNormalizesCommandToUppercase)
{
	CHECK_TRUE(parser.parse("nick", msg));
	STRCMP_EQUAL("NICK", msg.getCommand().c_str());

	CHECK_TRUE(parser.parse("PrIvMsG", msg));
	STRCMP_EQUAL("PRIVMSG", msg.getCommand().c_str());
}

/**
 * RFC 2812 2.3.1 — Command Format Validation (B/E: Numeric & Invalid)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                    ^^^^^^^
 * command    =  1*letter / 3digit
 * letter     =  %x41-5A / %x61-7A   ; A-Z / a-z
 * digit      =  %x30-39             ; 0-9
 */

TEST(MessageParser, ParseAcceptsThreeDigitNumericCommand)
{
	CHECK_TRUE(parser.parse("001", msg));
	STRCMP_EQUAL("001", msg.getCommand().c_str());

	CHECK_TRUE(parser.parse("433", msg));
	STRCMP_EQUAL("433", msg.getCommand().c_str());
}

TEST(MessageParser, ParseRejectsInvalidCommandFormat)
{
	CHECK_FALSE(parser.parse("01", msg));
	CHECK_FALSE(parser.parse("1234", msg));
	CHECK_FALSE(parser.parse("P1NG", msg));
	CHECK_FALSE(parser.parse("!CMD", msg));
}

/**
 * RFC 2812 2.3.1 — Prefix Parsing (O/E)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                 ^^^^^^^^^^
 * prefix     =  servername / ( nickname [ [ "!" user ] "@" host ] )
 */

TEST(MessageParser, ParseExtractsPrefixAndCommand)
{
	CHECK_TRUE(parser.parse(":nick!user@host PING", msg));
	STRCMP_EQUAL("nick!user@host", msg.getPrefix().c_str());
	STRCMP_EQUAL("PING", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());

	CHECK_TRUE(parser.parse(":irc.example.com   001", msg));
	STRCMP_EQUAL("irc.example.com", msg.getPrefix().c_str());
	STRCMP_EQUAL("001", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());
}

TEST(MessageParser, ParseRejectsEmptyOrCommandlessPrefix)
{
	CHECK_FALSE(parser.parse(":", msg));
	CHECK_FALSE(parser.parse(": PING", msg));
	CHECK_FALSE(parser.parse(":prefix", msg));
	CHECK_FALSE(parser.parse(":prefix   ", msg));
}

/**
 * RFC 2812 2.3.1 — Middle & Trailing Parameters (O/M)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                              ^^^^^^
 * params     =  *14( SPACE middle ) [ SPACE ":" trailing ]
 *            =/ 14( SPACE middle ) [ SPACE [ ":" ] trailing ]
 * middle     =  nospcrlfcl *( ":" / nospcrlfcl )
 * trailing   =  *( ":" / " " / nospcrlfcl )
 */

TEST(MessageParser, ParseExtractsMiddleParams)
{
	CHECK_TRUE(parser.parse("NICK alice", msg));
	STRCMP_EQUAL("NICK", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(1, msg.paramCount());
	STRCMP_EQUAL("alice", msg.getParam(0).c_str());

	CHECK_TRUE(parser.parse("PRIVMSG   #42   a:b", msg));
	STRCMP_EQUAL("PRIVMSG", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(2, msg.paramCount());
	STRCMP_EQUAL("#42", msg.getParam(0).c_str());
	STRCMP_EQUAL("a:b", msg.getParam(1).c_str());
}

TEST(MessageParser, ParseExtractsTrailingParam)
{
	CHECK_TRUE(parser.parse(":nick!u@h PRIVMSG #42 :hello  world", msg));
	STRCMP_EQUAL("nick!u@h", msg.getPrefix().c_str());
	STRCMP_EQUAL("PRIVMSG", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(2, msg.paramCount());
	STRCMP_EQUAL("#42", msg.getParam(0).c_str());
	STRCMP_EQUAL("hello  world", msg.getParam(1).c_str());

	CHECK_TRUE(parser.parse("PRIVMSG #42 :", msg));
	STRCMP_EQUAL("", msg.getPrefix().c_str());
	STRCMP_EQUAL("PRIVMSG", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(2, msg.paramCount());
	STRCMP_EQUAL("#42", msg.getParam(0).c_str());
	STRCMP_EQUAL("", msg.getParam(1).c_str());
}

/**
 * RFC 2812 2.3.1 — Max 15 Parameters Boundary (B: Boundaries)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                              ^^^^^^
 * params     =  *14( SPACE middle ) [ SPACE ":" trailing ]
 *            =/ 14( SPACE middle ) [ SPACE [ ":" ] trailing ]
 *               ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
 */

TEST(MessageParser, ParseCapsParamsAtFifteenAndAbsorbsRemainder)
{
	CHECK_TRUE(parser.parse(
		"CMD p1 p2 p3 p4 p5 p6 p7 p8 p9 p10 p11 p12 p13 p14 p15 p16 p17", msg));
	UNSIGNED_LONGS_EQUAL(15, msg.paramCount());
	STRCMP_EQUAL("p1", msg.getParam(0).c_str());
	STRCMP_EQUAL("p14", msg.getParam(13).c_str());
	STRCMP_EQUAL("p15 p16 p17", msg.getParam(14).c_str());

	CHECK_TRUE(parser.parse(
		"CMD p1 p2 p3 p4 p5 p6 p7 p8 p9 p10 p11 p12 p13 p14 :p15 p16", msg));
	UNSIGNED_LONGS_EQUAL(15, msg.paramCount());
	STRCMP_EQUAL("p14", msg.getParam(13).c_str());
	STRCMP_EQUAL("p15 p16", msg.getParam(14).c_str());
}

/**
 * RFC 2812 2.3.1 — Forbidden Octets in Line (E: Exceptional)
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *               ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
 * nospcrlfcl =  %x01-09 / %x0B-0C / %x0E-1F / %x21-39 / %x3B-FF
 *               ; any octet except NUL, CR, LF, " " and ":"
 * trailing   =  *( ":" / " " / nospcrlfcl )   ; NUL, CR, LF still forbidden
 */

TEST(MessageParser, ParseRejectsForbiddenBytes)
{
	CHECK_FALSE(parser.parse(std::string("PRIVMSG #42 :hi") + '\0' + "there", msg));
	CHECK_FALSE(parser.parse(std::string(":nick") + '\0' + " PING", msg));
	CHECK_FALSE(parser.parse("PRIVMSG #42 :hello\rworld", msg));
	CHECK_FALSE(parser.parse("PRIVMSG #42 :hello\nworld", msg));
	CHECK_FALSE(parser.parse("PING\r\n", msg));
}
