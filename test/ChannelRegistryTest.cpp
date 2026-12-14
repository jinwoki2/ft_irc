#include "CppUTest/TestHarness.h"
#include <string>
#include <vector>
#include "Channel.hpp"
#include "ChannelRegistry.hpp"
#include "Client.hpp"
#include "FailingNewAllocator.hpp"
#include "NumericCode.hpp"

TEST_GROUP(ChannelRegistry)
{
	ChannelRegistry	registry;

	void	setup() {}
	void	teardown() {}
};

/**
 * ChannelRegistry — Empty State & Safe Operations (Z: Zero)
 */

TEST(ChannelRegistry, EmptyRegistryReturnsNullAndSafeRemovals)
{
	POINTERS_EQUAL(NULL, registry.find("#42"));
	UNSIGNED_LONGS_EQUAL(0, registry.getChannelsOf(4).size());

	registry.removeIfEmpty("#42");
	UNSIGNED_LONGS_EQUAL(0, registry.removeClientFromAll(4).size());
}

/**
 * RFC 2812 2.2 — Case-Insensitive Channel Lookup & Creator Ownership (O / M / RAII)
 */

TEST(ChannelRegistry, GetOrCreateIndexesCaseInsensitivelyAndGrantsCreatorOp)
{
	Client	alice(4, "localhost");
	Client	bob(5, "localhost");
	bool	created = false;

	Channel&	ch1 = registry.getOrCreate("#42[]~", alice, created);
	CHECK_TRUE(created);
	STRCMP_EQUAL("#42[]~", ch1.getName().c_str());
	CHECK_TRUE(ch1.isMember(4));
	CHECK_TRUE(ch1.isOperator(4));
	POINTERS_EQUAL(&ch1, registry.find("#42{}^"));
	POINTERS_EQUAL(&ch1, registry.find("#42[]~"));

	// Existing channel lookup via RFC case mapping returns same channel without auto-adding bob.
	Channel&	ch2 = registry.getOrCreate("#42{}^", bob, created);
	CHECK_FALSE(created);
	POINTERS_EQUAL(&ch1, &ch2);
	CHECK_FALSE(ch2.isMember(5));
	CHECK_FALSE(ch2.isOperator(5));
	ch2.addMember(5, false);
	CHECK_TRUE(ch2.isMember(5));
	LONGS_EQUAL(2, ch2.memberCount());
}

TEST(ChannelRegistry, DestructorReleasesAllOwnedChannelsWithoutLeaks)
{
	ChannelRegistry	localRegistry;
	Client			alice(4, "localhost");
	bool			created = false;

	localRegistry.getOrCreate("#one", alice, created);
	localRegistry.getOrCreate("#two", alice, created);
	localRegistry.getOrCreate("&three", alice, created);

	CHECK_TRUE(localRegistry.find("#one") != NULL);
	CHECK_TRUE(localRegistry.find("#two") != NULL);
	CHECK_TRUE(localRegistry.find("&three") != NULL);
}

/**
 * ChannelRegistry — Empty Cleanup & Membership Queries (O / M)
 */

TEST(ChannelRegistry, RemoveIfEmptyOnlyDeletesWhenLastMemberLeaves)
{
	Client	alice(4, "localhost");
	bool	created = false;

	Channel&	chan = registry.getOrCreate("#Temp", alice, created);
	registry.removeIfEmpty("#temp");
	POINTERS_EQUAL(&chan, registry.find("#TEMP"));

	chan.removeMember(4);
	registry.removeIfEmpty("#temp");
	POINTERS_EQUAL(NULL, registry.find("#Temp"));
}

TEST(ChannelRegistry, GetChannelsOfReturnsAllJoinedChannels)
{
	Client	alice(4, "localhost");
	Client	bob(5, "localhost");
	bool	created = false;

	Channel&	chA = registry.getOrCreate("#alpha", alice, created);
	Channel&	chB = registry.getOrCreate("#beta", bob, created);
	Channel&	chC = registry.getOrCreate("#gamma", alice, created);
	chB.addMember(4, false);
	(void)chA;
	(void)chC;

	std::vector<Channel*>	aliceChannels = registry.getChannelsOf(4);
	UNSIGNED_LONGS_EQUAL(3, aliceChannels.size());
	POINTERS_EQUAL(&chA, aliceChannels[0]);
	POINTERS_EQUAL(&chB, aliceChannels[1]);
	POINTERS_EQUAL(&chC, aliceChannels[2]);

	std::vector<Channel*>	bobChannels = registry.getChannelsOf(5);
	UNSIGNED_LONGS_EQUAL(1, bobChannels.size());
	POINTERS_EQUAL(&chB, bobChannels[0]);
}

/**
 * ChannelRegistry — Disconnect Cleanup & OS fd Reuse Safety (M / B)
 */

TEST(ChannelRegistry, RemoveClientFromAllDeletesEmptyChannelsAndClearsStaleInvites)
{
	Client	alice(4, "localhost");
	Client	bob(5, "localhost");
	bool	created = false;

	Channel&	shared = registry.getOrCreate("#shared", alice, created);
	Channel&	solo = registry.getOrCreate("#solo", bob, created);
	Channel&	inviteOnly = registry.getOrCreate("#vip", alice, created);

	shared.addMember(5, false);
	inviteOnly.setInviteOnly(true);
	inviteOnly.invite(5); // bob invited to #vip but never joined
	(void)solo;

	std::vector<std::string>	removed = registry.removeClientFromAll(5);
	UNSIGNED_LONGS_EQUAL(2, removed.size());

	// #solo became empty and was deleted; #shared remains with alice.
	POINTERS_EQUAL(NULL, registry.find("#solo"));
	POINTERS_EQUAL(&shared, registry.find("#shared"));
	CHECK_FALSE(shared.isMember(5));
	CHECK_TRUE(shared.isMember(4));

	// OS fd reuse safety: bob (fd 5) disconnected before joining #vip, so a new
	// client reusing fd 5 must not inherit bob's stale invite.
	Client	charlie(5, "other.host");
	int		err = 0;

	CHECK_FALSE(inviteOnly.isInvited(charlie.getFd()));
	CHECK_FALSE(inviteOnly.canJoin(charlie.getFd(), "", err));
	LONGS_EQUAL(ERR_INVITEONLYCHAN, err);
}

/**
 * ChannelRegistry — OOM Safety (Strong Exception Guarantee)
 *
 * When allocating/initializing a new Channel or inserting into _byNormName
 * throws std::bad_alloc, getOrCreate() must delete the Channel* and rethrow
 * with zero leaks and created == false.
 */

TEST_GROUP(ChannelRegistryOom)
{
	void	setup() {}
	void	teardown()
	{
		setCurrentNewAllocatorToDefault();
	}
};

TEST(ChannelRegistryOom, GetOrCreateNeverLeaksOrCorruptsStateOnOom)
{
	Client		alice(4, "localhost");
	std::string	chanName("#42");
	int			throwCount = 0;
	bool		succeeded = false;

	for (int failAfter = 0; failAfter < 10; ++failAfter) {
		ChannelRegistry		localRegistry;
		FailingNewAllocator	failingAlloc(failAfter);
		bool				created = true;
		bool				threw = false;

		try {
			ScopedNewAllocator	guard(&failingAlloc);
			localRegistry.getOrCreate(chanName, alice, created);
		}
		catch (const std::bad_alloc&) {
			threw = true;
			++throwCount;
		}

		if (threw) {
			CHECK_FALSE(created);
			POINTERS_EQUAL(NULL, localRegistry.find(chanName));
		}
		else {
			CHECK_TRUE(created);
			CHECK_TRUE(localRegistry.find(chanName) != NULL);
			succeeded = true;
			break;
		}
	}
	CHECK_TRUE(throwCount > 0);
	CHECK_TRUE(succeeded);
}

TEST(ChannelRegistryOom, PurgeClientSucceedsWithZeroAllocationsUnderImmediateOom)
{
	FailingNewAllocator	failingAlloc(0);
	ChannelRegistry		localRegistry;
	Client				alice(4, "localhost");
	Client				bob(5, "localhost");
	bool				created = false;

	Channel&	shared = localRegistry.getOrCreate("#shared", alice, created);
	shared.addMember(bob.getFd(), false);
	localRegistry.getOrCreate("#solo", alice, created);
	Channel&	vip = localRegistry.getOrCreate("#vip", bob, created);
	vip.setInviteOnly(true);
	vip.invite(alice.getFd());

	// Even with 0 heap allocations allowed, purgeClient must clean all channel state.
	{
		ScopedNewAllocator	guard(&failingAlloc);
		localRegistry.purgeClient(alice.getFd());
	}

	POINTERS_EQUAL(NULL, localRegistry.find("#solo"));
	CHECK_TRUE(localRegistry.find("#shared") != NULL);
	CHECK_FALSE(shared.isMember(alice.getFd()));
	CHECK_FALSE(shared.isOperator(alice.getFd()));
	CHECK_TRUE(shared.isMember(bob.getFd()));
	CHECK_FALSE(vip.isInvited(alice.getFd()));
}
