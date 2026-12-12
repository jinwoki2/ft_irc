#include "CppUTest/TestHarness.h"
#include <string>
#include "IClock.hpp"
#include "SystemClock.hpp"

TEST_GROUP(SystemClock)
{
	void	setup() {}
	void	teardown() {}
};

TEST(SystemClock, ImplementsIClockWithValidEpochAndSingleLineTimestamp)
{
	SystemClock	sysClock;
	IClock*		clock = &sysClock;

	CHECK_TRUE(clock->now() > 0);
	std::string	formatted = clock->nowFormatted();
	CHECK_FALSE(formatted.empty());
	CHECK_TRUE(formatted.find('\n') == std::string::npos);
	CHECK_TRUE(formatted.find('\r') == std::string::npos);
}
