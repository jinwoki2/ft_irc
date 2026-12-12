#ifndef SYSTEMCLOCK_HPP
# define SYSTEMCLOCK_HPP

# include <ctime>
# include <string>
# include "IClock.hpp"

class SystemClock : public IClock
{
public:
	virtual ~SystemClock(void);
	virtual std::time_t	now(void) const;
	virtual std::string	nowFormatted(void) const;
};

#endif /* SYSTEMCLOCK_HPP */
