#include <stdexcept>
#include "CppUTest/TestHarness.h"
#include "Message.hpp"

TEST_GROUP(Message)
{
	void	setup() {}
	void	teardown() {}
};

/**
 * RFC 2812 2.3.1 — Message: [PREFIX]
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                     ^^^^^^
 * prefix     =  servername / ( nickname [ [ "!" user ] "@" host ] )
 */

TEST(Message, DefaultPrefixIsEmpty)
{
	const Message	msg;

	STRCMP_EQUAL("", msg.getPrefix().c_str());
}

TEST(Message, SetPrefixUpdatesPrefix)
{
	Message	msg;

	msg.setPrefix("nick!user@host");
	STRCMP_EQUAL("nick!user@host", msg.getPrefix().c_str());
}

TEST(Message, SetPrefixOverwritesPreviousValue)
{
	Message	msg;

	msg.setPrefix("first.server");
	msg.setPrefix("nick!user@host");
	STRCMP_EQUAL("nick!user@host", msg.getPrefix().c_str());

	msg.setPrefix("");
	STRCMP_EQUAL("", msg.getPrefix().c_str());
}

/**
 * RFC 2812 2.3.1 — Message: [COMMAND]
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                    ^^^^^^^
 * command    =  1*letter / 3digit
 */

TEST(Message, DefaultCommandIsEmpty)
{
	const Message	msg;

	STRCMP_EQUAL("", msg.getCommand().c_str());
}

TEST(Message, SetCommandUpdatesCommand)
{
	Message	msg;

	msg.setCommand("PRIVMSG");
	STRCMP_EQUAL("PRIVMSG", msg.getCommand().c_str());
}

TEST(Message, SetCommandOverwritesPreviousValue)
{
	Message	msg;

	msg.setCommand("NICK");
	msg.setCommand("JOIN");
	STRCMP_EQUAL("JOIN", msg.getCommand().c_str());

	msg.setCommand("");
	STRCMP_EQUAL("", msg.getCommand().c_str());
}

/**
 * RFC 2812 2.3.1 — Message: [PARAMS]
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *                                              ^^^^^^
 * params     =  *14( SPACE middle ) [ SPACE ":" trailing ]
 *            =/ 14( SPACE middle ) [ SPACE [ ":" ] trailing ]
 */

TEST(Message, DefaultParamsAreEmpty)
{
	const Message	msg;

	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());
	CHECK_TRUE(msg.getParams().empty());
}

TEST(Message, AddParamAppendsSingleParam)
{
	Message	msg;

	msg.addParam("#42");
	UNSIGNED_LONGS_EQUAL(1, msg.paramCount());
	STRCMP_EQUAL("#42", msg.getParams()[0].c_str());
}

TEST(Message, AddParamPreservesOrderForMultipleParams)
{
	Message	msg;

	msg.addParam("#42");
	msg.addParam("hello world");
	msg.addParam("");
	UNSIGNED_LONGS_EQUAL(3, msg.paramCount());
	STRCMP_EQUAL("#42", msg.getParams()[0].c_str());
	STRCMP_EQUAL("hello world", msg.getParams()[1].c_str());
	STRCMP_EQUAL("", msg.getParams()[2].c_str());
}

TEST(Message, GetParamReturnsParamAtValidIndex)
{
	Message	msg;

	msg.addParam("#42");
	msg.addParam("hello world");

	const Message&	constMsg = msg;
	STRCMP_EQUAL("#42", constMsg.getParam(0).c_str());
	STRCMP_EQUAL("hello world", constMsg.getParam(1).c_str());
}

TEST(Message, GetParamThrowsOutOfRangeWhenInvalidIndex)
{
	const Message	emptyMsg;
	bool			threwEmpty = false;

	try
	{
		emptyMsg.getParam(0);
	}
	catch (const std::out_of_range&)
	{
		threwEmpty = true;
	}
	CHECK_TRUE(threwEmpty);

	Message	msg;
	msg.addParam("#42");
	bool	threwBoundary = false;

	try
	{
		msg.getParam(1);
	}
	catch (const std::out_of_range&)
	{
		threwBoundary = true;
	}
	CHECK_TRUE(threwBoundary);
}

/**
 * RFC 2812 2.3.1 — Message: [RESET / REUSE]
 *
 * message    =  [ ":" prefix SPACE ] command [ params ] crlf
 *               ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
 */

TEST(Message, ClearResetsAllFields)
{
	Message	msg;

	msg.clear();
	STRCMP_EQUAL("", msg.getPrefix().c_str());
	STRCMP_EQUAL("", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());

	msg.setPrefix("nick!user@host");
	msg.setCommand("PRIVMSG");
	msg.addParam("#42");
	msg.addParam("hello world");

	msg.clear();
	STRCMP_EQUAL("", msg.getPrefix().c_str());
	STRCMP_EQUAL("", msg.getCommand().c_str());
	UNSIGNED_LONGS_EQUAL(0, msg.paramCount());
	CHECK_TRUE(msg.getParams().empty());
}

