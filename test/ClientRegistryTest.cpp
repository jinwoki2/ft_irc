#include "CppUTest/TestHarness.h"
#include "Client.hpp"
#include "ClientRegistry.hpp"
#include "FailingNewAllocator.hpp"

TEST_GROUP(ClientRegistry)
{
	ClientRegistry	registry;

	void	setup() {}
	void	teardown() {}
};

/**
 * ClientRegistry — Empty State & Safe Lookup/Removal (Z: Zero)
 */

TEST(ClientRegistry, EmptyRegistryReturnsNullAndSafeRemove)
{
	POINTERS_EQUAL(NULL, registry.findByFd(4));
	POINTERS_EQUAL(NULL, registry.findByNick("alice"));
	CHECK_FALSE(registry.isNickInUse("alice"));

	registry.remove(4);
	POINTERS_EQUAL(NULL, registry.findByFd(4));
}

/**
 * ClientRegistry — fd Ownership & Lifecycle (O: One / RAII)
 */

TEST(ClientRegistry, CreateAndFindByFdManagesClientLifecycle)
{
	Client&	created = registry.create(4, "127.0.0.1");

	POINTERS_EQUAL(&created, registry.findByFd(4));
	LONGS_EQUAL(4, created.getFd());
	STRCMP_EQUAL("127.0.0.1", created.getHost().c_str());

	registry.remove(4);
	POINTERS_EQUAL(NULL, registry.findByFd(4));
}

TEST(ClientRegistry, DestructorReleasesAllOwnedClientsWithoutLeaks)
{
	ClientRegistry	localRegistry;

	localRegistry.create(4, "host1");
	localRegistry.create(5, "host2");
	localRegistry.create(6, "host3");

	CHECK_TRUE(localRegistry.findByFd(4) != NULL);
	CHECK_TRUE(localRegistry.findByFd(5) != NULL);
	CHECK_TRUE(localRegistry.findByFd(6) != NULL);
}

/**
 * RFC 2812 2.2 — Case-Insensitive Nickname Indexing (O/M/B)
 *
 * "Because of IRC's Scandinavian origin, the characters '{}|^' are considered
 *  to be the lower case equivalents of the characters '[]\~', respectively."
 */

TEST(ClientRegistry, UpdateNickIndexesCaseInsensitivelyWithRfcMapping)
{
	Client&	client = registry.create(4, "localhost");

	registry.updateNick(client, "Alice[]~");

	STRCMP_EQUAL("Alice[]~", client.getNickname().c_str());
	POINTERS_EQUAL(&client, registry.findByNick("alice{}^"));
	POINTERS_EQUAL(&client, registry.findByNick("ALICE[]~"));
	CHECK_TRUE(registry.isNickInUse("alice{}^"));
	CHECK_FALSE(registry.isNickInUse("bob"));
}

TEST(ClientRegistry, UpdateNickReleasesOldNickAndIndexesNewNick)
{
	Client&	client = registry.create(4, "localhost");

	registry.updateNick(client, "Alice");
	registry.updateNick(client, "Bob");

	STRCMP_EQUAL("Bob", client.getNickname().c_str());
	POINTERS_EQUAL(NULL, registry.findByNick("alice"));
	CHECK_FALSE(registry.isNickInUse("alice"));
	POINTERS_EQUAL(&client, registry.findByNick("BOB"));
	CHECK_TRUE(registry.isNickInUse("bob"));
}

TEST(ClientRegistry, UpdateNickWithSameNormalizedNickPreservesIndex)
{
	Client&	client = registry.create(4, "localhost");

	registry.updateNick(client, "Alice");
	registry.updateNick(client, "ALICE");

	STRCMP_EQUAL("ALICE", client.getNickname().c_str());
	POINTERS_EQUAL(&client, registry.findByNick("alice"));
	CHECK_TRUE(registry.isNickInUse("alice"));
}

TEST(ClientRegistry, UpdateNickIgnoresEmptyNickname)
{
	Client&	client = registry.create(4, "localhost");

	registry.updateNick(client, "Alice");
	registry.updateNick(client, "");

	STRCMP_EQUAL("Alice", client.getNickname().c_str());
	POINTERS_EQUAL(&client, registry.findByNick("alice"));
	CHECK_TRUE(registry.isNickInUse("alice"));
}

/**
 * OS fd Reuse Safety (ARCHITECTURE_AND_SPRINT.md)
 *
 * Removing fd 4 must clear both the Client object and its nickname index so
 * that a subsequent connection reusing fd 4 starts with completely clean state.
 */

TEST(ClientRegistry, ReusingFdAfterRemoveHasNoStaleState)
{
	Client&	first = registry.create(4, "old.host");
	first.acceptPassword();
	registry.updateNick(first, "alice");
	first.setUserInfo("alice", "Alice");
	CHECK_TRUE(first.tryCompleteRegistration());

	registry.remove(4);
	POINTERS_EQUAL(NULL, registry.findByFd(4));
	POINTERS_EQUAL(NULL, registry.findByNick("alice"));
	CHECK_FALSE(registry.isNickInUse("alice"));

	Client&	second = registry.create(4, "new.host");
	POINTERS_EQUAL(&second, registry.findByFd(4));
	STRCMP_EQUAL("new.host", second.getHost().c_str());
	STRCMP_EQUAL("", second.getNickname().c_str());
	CHECK_FALSE(second.isRegistered());
}

/**
 * ClientRegistry — OOM Safety (Strong Exception Guarantee)
 *
 * When inserting a newly allocated Client* into _byFd throws std::bad_alloc,
 * create() must delete the Client* and rethrow with zero leaks.
 */

TEST_GROUP(ClientRegistryOom)
{
	ClientRegistry	registry;

	void	setup() {}
	void	teardown()
	{
		setCurrentNewAllocatorToDefault();
	}
};

TEST(ClientRegistryOom, CreateDeletesClientAndRethrowsOnMapInsertOom)
{
	bool				threw = false;
	std::string			host("host");
	// Allow 1st allocation (new Client), fail on map node insertion.
	FailingNewAllocator	failingAlloc(1);

	try {
		ScopedNewAllocator	guard(&failingAlloc);
		registry.create(4, host);
	}
	catch (const std::bad_alloc&) {
		threw = true;
	}

	CHECK_TRUE(threw);
	POINTERS_EQUAL(NULL, registry.findByFd(4));
}

TEST(ClientRegistryOom, RemoveSucceedsWithZeroAllocationsUnderImmediateOom)
{
	FailingNewAllocator	failingAlloc(0);
	Client&				alice = registry.create(4, "localhost");

	// Use a nick longer than SSO to prove remove() does not allocate for normalization.
	registry.updateNick(alice, "AliceLongNickname12345");
	CHECK_TRUE(registry.isNickInUse("alicelongnickname12345"));

	{
		ScopedNewAllocator	guard(&failingAlloc);
		registry.remove(4);
	}

	POINTERS_EQUAL(NULL, registry.findByFd(4));
	POINTERS_EQUAL(NULL, registry.findByNick("AliceLongNickname12345"));
	CHECK_FALSE(registry.isNickInUse("alicelongnickname12345"));
}
