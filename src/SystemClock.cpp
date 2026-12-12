#include "SystemClock.hpp"
#include <ctime>

SystemClock::~SystemClock(void)
{
}

std::time_t	SystemClock::now(void) const
{
	return (std::time(NULL));
}

std::string	SystemClock::nowFormatted(void) const
{
	std::time_t		raw = this->now();
	std::tm*		local = std::localtime(&raw);

	if (local == NULL)
		return ("Thu Jan 01 1970 00:00:00");

	char		buf[64];
	std::size_t	len = std::strftime(buf, sizeof(buf), "%a %b %d %Y %H:%M:%S", local);
	if (len == 0)
		return ("Thu Jan 01 1970 00:00:00");
	return (std::string(buf, len));
}
