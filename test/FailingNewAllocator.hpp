#ifndef FAILINGNEWALLOCATOR_HPP
# define FAILINGNEWALLOCATOR_HPP

# include <new>
# include "CppUTest/TestMemoryAllocator.h"

/**
 * Test Double for CppUTest's global operator new allocator.
 * Throws std::bad_alloc after `failAfter` successful allocations (default: 0,
 * failing immediately on the very next `new`) to test OOM catch/cleanup paths.
 */
class FailingNewAllocator : public TestMemoryAllocator
{
private:
	int						_failAfter;
	TestMemoryAllocator*	_fallback;

public:
	explicit FailingNewAllocator(int failAfter = 0,
								 TestMemoryAllocator* fallback = getCurrentNewAllocator())
		: TestMemoryAllocator(fallback->name(), fallback->alloc_name(), fallback->free_name()),
		  _failAfter(failAfter),
		  _fallback(fallback)
	{
	}

	virtual char*	alloc_memory(size_t size, const char* file, size_t line)
	{
		if (this->_failAfter <= 0)
			throw std::bad_alloc();
		--this->_failAfter;
		return (this->_fallback->alloc_memory(size, file, line));
	}
};

/**
 * RAII scope guard that temporarily swaps CppUTest's current new allocator
 * and always restores the previous allocator on scope exit (even on throw).
 */
class ScopedNewAllocator
{
private:
	TestMemoryAllocator*	_previous;

	ScopedNewAllocator(const ScopedNewAllocator&);
	ScopedNewAllocator&	operator=(const ScopedNewAllocator&);

public:
	explicit ScopedNewAllocator(TestMemoryAllocator* next)
		: _previous(getCurrentNewAllocator())
	{
		setCurrentNewAllocator(next);
	}

	~ScopedNewAllocator(void)
	{
		setCurrentNewAllocator(this->_previous);
	}
};

#endif /* FAILINGNEWALLOCATOR_HPP */
