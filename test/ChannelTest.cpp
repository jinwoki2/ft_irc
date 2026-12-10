#include "CppUTest/TestHarness.h"
#include "Channel.hpp"
#include "FailingNewAllocator.hpp"
#include "NumericCode.hpp"

TEST_GROUP(Channel)
{
	void	setup() {}
	void	teardown() {}
};

/**
 * Channel — Initial State (Z: Zero)
 */

TEST(Channel, StartsEmptyWithOriginalNameAndAllModesDisabled)
{
	Channel	chan("#42Gyeongsan");

	STRCMP_EQUAL("#42Gyeongsan", chan.getName().c_str());
	CHECK_TRUE(chan.empty());
	UNSIGNED_LONGS_EQUAL(0, chan.memberCount());
	CHECK_FALSE(chan.hasTopic());
	STRCMP_EQUAL("", chan.getTopic().c_str());
	STRCMP_EQUAL("", chan.getTopicSetter().c_str());
	LONGS_EQUAL(0, chan.getTopicSetAt());
	CHECK_FALSE(chan.isInviteOnly());
	CHECK_FALSE(chan.isTopicRestricted());
	CHECK_FALSE(chan.hasKey());
	STRCMP_EQUAL("", chan.getKey().c_str());
	CHECK_FALSE(chan.hasUserLimit());
	UNSIGNED_LONGS_EQUAL(0, chan.getUserLimit());
	STRCMP_EQUAL("+", chan.getModeString(true).c_str());
	STRCMP_EQUAL("+", chan.getModeString(false).c_str());
}

/**
 * Channel — Membership & Operator Privileges (O / M / E)
 */

TEST(Channel, AddRemoveMembersAndManageOperators)
{
	Channel	chan("#general");

	chan.addMember(4, true);
	chan.addMember(5, false);
	chan.addMember(5, false); // idempotent

	CHECK_FALSE(chan.empty());
	UNSIGNED_LONGS_EQUAL(2, chan.memberCount());
	CHECK_TRUE(chan.isMember(4));
	CHECK_TRUE(chan.isOperator(4));
	CHECK_TRUE(chan.isMember(5));
	CHECK_FALSE(chan.isOperator(5));

	// Promoting a member succeeds; promoting a non-member is ignored.
	chan.setOperator(5, true);
	CHECK_TRUE(chan.isOperator(5));
	chan.setOperator(99, true);
	CHECK_FALSE(chan.isMember(99));
	CHECK_FALSE(chan.isOperator(99));

	// Demoting preserves membership.
	chan.setOperator(5, false);
	CHECK_TRUE(chan.isMember(5));
	CHECK_FALSE(chan.isOperator(5));

	// Removing a member clears operator status too; missing fd is a no-op.
	chan.removeMember(4);
	CHECK_FALSE(chan.isMember(4));
	CHECK_FALSE(chan.isOperator(4));
	UNSIGNED_LONGS_EQUAL(1, chan.memberCount());

	chan.removeMember(999);
	UNSIGNED_LONGS_EQUAL(1, chan.memberCount());
}

/**
 * RFC 2812 3.2.1 — Channel::canJoin (+i 473 / +k 475 / +l 471)
 */

TEST(Channel, CanJoinAllowsUnrestrictedChannelAndEnforcesInviteOnly)
{
	Channel	chan("#secret");
	int		err = -1;

	CHECK_TRUE(chan.canJoin(4, "", err));
	LONGS_EQUAL(0, err);

	chan.setInviteOnly(true);
	CHECK_FALSE(chan.canJoin(4, "", err));
	LONGS_EQUAL(ERR_INVITEONLYCHAN, err);

	chan.invite(4);
	CHECK_TRUE(chan.isInvited(4));
	CHECK_TRUE(chan.canJoin(4, "", err));
	LONGS_EQUAL(0, err);

	// Joining consumes the pending invitation.
	chan.addMember(4, false);
	CHECK_FALSE(chan.isInvited(4));
	chan.removeMember(4);
	CHECK_FALSE(chan.canJoin(4, "", err));
	LONGS_EQUAL(ERR_INVITEONLYCHAN, err);

	// Explicitly revoking an invite blocks join again.
	chan.invite(4);
	chan.removeInvite(4);
	CHECK_FALSE(chan.isInvited(4));
	CHECK_FALSE(chan.canJoin(4, "", err));
	LONGS_EQUAL(ERR_INVITEONLYCHAN, err);
}

TEST(Channel, CanJoinEnforcesChannelKeyAndClearKey)
{
	Channel	chan("#locked");
	int		err = 0;

	chan.setKey("Pass123");
	CHECK_TRUE(chan.hasKey());
	STRCMP_EQUAL("Pass123", chan.getKey().c_str());

	CHECK_FALSE(chan.canJoin(4, "", err));
	LONGS_EQUAL(ERR_BADCHANNELKEY, err);

	CHECK_FALSE(chan.canJoin(4, "pass123", err));
	LONGS_EQUAL(ERR_BADCHANNELKEY, err);

	CHECK_TRUE(chan.canJoin(4, "Pass123", err));
	LONGS_EQUAL(0, err);

	chan.clearKey();
	CHECK_FALSE(chan.hasKey());
	CHECK_TRUE(chan.canJoin(4, "", err));
	LONGS_EQUAL(0, err);
}

TEST(Channel, CanJoinEnforcesUserLimitAtExactBoundary)
{
	Channel	chan("#small");
	int		err = -1;

	chan.setUserLimit(2);
	CHECK_TRUE(chan.hasUserLimit());
	UNSIGNED_LONGS_EQUAL(2, chan.getUserLimit());

	chan.addMember(4, true);
	CHECK_TRUE(chan.canJoin(5, "", err));
	LONGS_EQUAL(0, err);

	chan.addMember(5, false);
	CHECK_FALSE(chan.canJoin(6, "", err));
	LONGS_EQUAL(ERR_CHANNELISFULL, err);

	// Existing member still passes canJoin even when full.
	CHECK_TRUE(chan.canJoin(5, "", err));
	LONGS_EQUAL(0, err);

	// Leaving frees a slot; clearing limit allows unlimited joins.
	chan.removeMember(5);
	CHECK_TRUE(chan.canJoin(6, "", err));
	LONGS_EQUAL(0, err);

	chan.addMember(6, false);
	chan.clearUserLimit();
	CHECK_FALSE(chan.hasUserLimit());
	CHECK_TRUE(chan.canJoin(7, "", err));
	LONGS_EQUAL(0, err);

	chan.addMember(7, true);
	LONGS_EQUAL(3, chan.memberCount());
	CHECK_TRUE(chan.isOperator(7));
}

TEST(Channel, CanJoinChecksRestrictionsInPriorityOrder)
{
	Channel	chan("#strict");
	int		err = -1;

	chan.addMember(4, true);
	chan.setInviteOnly(true);
	chan.setKey("k1");
	chan.setUserLimit(1);

	// 1) +i checked before +k and +l.
	CHECK_FALSE(chan.canJoin(5, "wrong", err));
	LONGS_EQUAL(ERR_INVITEONLYCHAN, err);

	// 2) Once invited, +k checked before +l.
	chan.invite(5);
	CHECK_FALSE(chan.canJoin(5, "wrong", err));
	LONGS_EQUAL(ERR_BADCHANNELKEY, err);

	// 3) Once key matches, +l blocks full channel.
	CHECK_FALSE(chan.canJoin(5, "k1", err));
	LONGS_EQUAL(ERR_CHANNELISFULL, err);
}

/**
 * Channel — Topic & Mode String (324 RPL_CHANNELMODEIS)
 */

TEST(Channel, SetTopicStoresAndClearsMetadata)
{
	Channel	chan("#news");

	chan.setTopic("Welcome to 42", "alice!u@h", 1700000123);
	CHECK_TRUE(chan.hasTopic());
	STRCMP_EQUAL("Welcome to 42", chan.getTopic().c_str());
	STRCMP_EQUAL("alice!u@h", chan.getTopicSetter().c_str());
	LONGS_EQUAL(1700000123, chan.getTopicSetAt());

	chan.setTopic("", "alice!u@h", 1700000999);
	CHECK_FALSE(chan.hasTopic());
	STRCMP_EQUAL("", chan.getTopic().c_str());
	STRCMP_EQUAL("", chan.getTopicSetter().c_str());
	LONGS_EQUAL(0, chan.getTopicSetAt());
}

TEST(Channel, GetModeStringFormatsFlagsAndMasksKeyForNonMembers)
{
	Channel	chan("#modes");

	chan.setInviteOnly(true);
	chan.setTopicRestricted(true);
	STRCMP_EQUAL("+it", chan.getModeString(true).c_str());
	STRCMP_EQUAL("+it", chan.getModeString(false).c_str());

	chan.setKey("secret");
	chan.setUserLimit(42);
	STRCMP_EQUAL("+itkl secret 42", chan.getModeString(true).c_str());
	STRCMP_EQUAL("+itkl * 42", chan.getModeString(false).c_str());

	chan.setInviteOnly(false);
	chan.clearKey();
	STRCMP_EQUAL("+tl 42", chan.getModeString(true).c_str());
	STRCMP_EQUAL("+tl 42", chan.getModeString(false).c_str());
}

/**
 * Channel — OOM Safety (Strong Exception Guarantee)
 *
 * When inserting into _operators throws std::bad_alloc, addMember(fd, true)
 * must roll back _members and preserve any pending invitation without leaking.
 */

TEST_GROUP(ChannelOom)
{
	void	setup() {}
	void	teardown()
	{
		setCurrentNewAllocatorToDefault();
	}
};

TEST(ChannelOom, AddMemberAsOpRollsBackMemberAndPreservesInviteOnOom)
{
	Channel	chan("#oom");
	chan.invite(4);

	int	throwCount = 0;
	for (int failAfter = 0; failAfter < 2; ++failAfter) {
		FailingNewAllocator	failingAlloc(failAfter);
		bool				threw = false;
		try {
			ScopedNewAllocator	guard(&failingAlloc);
			chan.addMember(4, true);
		}
		catch (const std::bad_alloc&) {
			threw = true;
			++throwCount;
		}
		CHECK_TRUE(threw);
		CHECK_FALSE(chan.isMember(4));
		CHECK_FALSE(chan.isOperator(4));
		CHECK_TRUE(chan.isInvited(4));
		CHECK_TRUE(chan.empty());
	}
	LONGS_EQUAL(2, throwCount);
}
