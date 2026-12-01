#include "CppUTest/TestHarness.h"
#include "Client.hpp"

TEST_GROUP(Client)
{
	void	setup() {}
	void	teardown() {}
};

/**
 * RFC 2812 3.1 — Connection Registration (Z: Zero)
 *
 * Registration requires PASS, NICK, and USER to be completed.
 * A newly connected client has completed none of them and is not registered.
 */

TEST(Client, NewClientCannotCompleteRegistration)
{
	Client	client(4, "localhost");

	CHECK_FALSE(client.isRegistered());
	CHECK_FALSE(client.isCapNegotiating());
	CHECK_FALSE(client.tryCompleteRegistration());
	CHECK_FALSE(client.isRegistered());
}

/**
 * RFC 2812 3.1 — Connection Registration (O: One / B: Boundaries)
 *
 * All three of PASS, NICK, and USER must be satisfied to complete registration.
 * Missing any single requirement keeps the client unregistered.
 */

TEST(Client, RegistrationCompletesWhenPassNickAndUserAreSet)
{
	Client	client(4, "localhost");

	client.acceptPassword();
	client.setNickname("alice");
	client.setUserInfo("aliceuser", "Alice Smith");

	CHECK_TRUE(client.tryCompleteRegistration());
	CHECK_TRUE(client.isRegistered());
}

TEST(Client, RegistrationFailsWhenAnyRequirementIsMissing)
{
	{
		Client	missingUser(4, "localhost");
		missingUser.acceptPassword();
		missingUser.setNickname("alice");
		CHECK_FALSE(missingUser.tryCompleteRegistration());
		CHECK_FALSE(missingUser.isRegistered());
	}
	{
		Client	missingNick(5, "localhost");
		missingNick.acceptPassword();
		missingNick.setUserInfo("aliceuser", "Alice Smith");
		CHECK_FALSE(missingNick.tryCompleteRegistration());
		CHECK_FALSE(missingNick.isRegistered());
	}
	{
		Client	missingPass(6, "localhost");
		missingPass.setNickname("alice");
		missingPass.setUserInfo("aliceuser", "Alice Smith");
		CHECK_FALSE(missingPass.tryCompleteRegistration());
		CHECK_FALSE(missingPass.isRegistered());
	}
}

/**
 * RFC 2812 3.1 — Registration Idempotency (M: Many)
 *
 * Welcome replies (001-004) must be sent only once when registration completes.
 * Subsequent calls to tryCompleteRegistration() must return false.
 */

TEST(Client, RegistrationCompletesOnlyOnce)
{
	Client	client(4, "localhost");

	client.acceptPassword();
	client.setNickname("alice");
	client.setUserInfo("aliceuser", "Alice Smith");

	CHECK_TRUE(client.tryCompleteRegistration());
	CHECK_FALSE(client.tryCompleteRegistration());
	CHECK_TRUE(client.isRegistered());
}

/**
 * IRCv3 Capability Negotiation (CAP LS / CAP END) (E/S)
 *
 * While CAP negotiation is active (e.g., Irssi sends CAP LS on connect),
 * registration is deferred until CAP END clears the negotiation flag.
 */

TEST(Client, RegistrationIsDeferredDuringCapNegotiation)
{
	Client	client(4, "localhost");

	client.setCapNegotiating(true);
	CHECK_TRUE(client.isCapNegotiating());

	client.acceptPassword();
	client.setNickname("alice");
	client.setUserInfo("aliceuser", "Alice Smith");

	CHECK_FALSE(client.tryCompleteRegistration());
	CHECK_FALSE(client.isRegistered());

	client.setCapNegotiating(false);
	CHECK_FALSE(client.isCapNegotiating());

	CHECK_TRUE(client.tryCompleteRegistration());
	CHECK_TRUE(client.isRegistered());
}

/**
 * RFC 2812 2.3.1 — Client Prefix & Identity
 *
 * prefix = servername / ( nickname [ [ "!" user ] "@" host ] )
 *                         ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^
 */

TEST(Client, GetPrefixReturnsNickUserHostFormat)
{
	Client	client(4, "127.0.0.1");

	client.setNickname("alice");
	client.setUserInfo("aliceuser", "Alice Smith");

	const Client&	constClient = client;
	LONGS_EQUAL(4, constClient.getFd());
	STRCMP_EQUAL("127.0.0.1", constClient.getHost().c_str());
	STRCMP_EQUAL("alice", constClient.getNickname().c_str());
	STRCMP_EQUAL("aliceuser", constClient.getUsername().c_str());
	STRCMP_EQUAL("Alice Smith", constClient.getRealname().c_str());
	STRCMP_EQUAL("alice!aliceuser@127.0.0.1", constClient.getPrefix().c_str());
}

TEST(Client, EmptyNicknameIsIgnoredAndDoesNotEnableRegistration)
{
	Client	client(4, "localhost");

	client.acceptPassword();
	client.setUserInfo("alice", "Alice");
	client.setNickname("");
	CHECK_FALSE(client.tryCompleteRegistration());
	STRCMP_EQUAL("", client.getNickname().c_str());

	std::string	emptyNick;
	client.swapNickname(emptyNick);
	CHECK_FALSE(client.tryCompleteRegistration());

	client.setNickname("alice");
	client.setNickname("");
	STRCMP_EQUAL("alice", client.getNickname().c_str());
}
