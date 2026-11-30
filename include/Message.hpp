// Parsed IRC message value object ([:prefix] COMMAND [params...]).
// Syntax validation and normalization are handled by MessageParser.

#ifndef MESSAGE_HPP
# define MESSAGE_HPP

# include <cstddef>
# include <string>
# include <vector>

class Message
{

private:
	std::string					_prefix;
	std::string					_command;
	std::vector<std::string>	_params;

public:
	const std::string&				getPrefix(void) const;
	void							setPrefix(const std::string& prefix);
	const std::string&				getCommand(void) const;
	void							setCommand(const std::string& command);
	const std::vector<std::string>&	getParams(void) const;
	std::size_t						paramCount(void) const;
	void							addParam(const std::string& param);
	// Throws std::out_of_range if idx >= paramCount().
	const std::string&				getParam(std::size_t idx) const;
	void							clear(void);

};

#endif /* MESSAGE_HPP */