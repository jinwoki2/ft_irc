#include "MessageParser.hpp"
#include "Message.hpp"

/* ------------------------------------------------------------------------- */
//	parse
/* ------------------------------------------------------------------------- */

static bool	isLower(char c)
{
	return ('a' <= c && c <= 'z');
}

static bool	isLetter(char c)
{
	return (('A' <= c && c <= 'Z') || isLower(c));
}

static bool	isDigit(char c)
{
	return ('0' <= c && c <= '9');
}

static void	convertLowerToUpper(char& c)
{
	c = static_cast<char>(c - ('a' - 'A'));
}

static std::string	toUpper(const std::string& str)
{
	std::string	res(str);

	for (std::string::iterator it = res.begin(); it != res.end(); ++it) {
		if (isLower(*it))
			convertLowerToUpper(*it);
	}
	return (res);
}

static bool	isAlphabeticCommand(const std::string& cmd)
{
	if (cmd.empty())
		return (false);
	for (std::string::const_iterator it = cmd.begin(); it != cmd.end(); ++it) {
		if (!isLetter(*it))
			return (false);
	}
	return (true);
}

static bool	isThreeNumericCommand(const std::string& cmd)
{
	if (cmd.size() != 3)
		return (false);
	for (std::string::const_iterator it = cmd.begin(); it != cmd.end(); ++it) {
		if (!isDigit(*it))
			return (false);
	}
	return (true);
}

static bool	isValidCommand(const std::string& cmd)
{
	return (isAlphabeticCommand(cmd) || isThreeNumericCommand(cmd));
}

static bool	hasForbiddenBytes(const std::string& line)
{
	for (std::string::const_iterator it = line.begin(); it != line.end(); ++it) {
		if (*it == '\0' || *it == '\r' || *it == '\n')
			return (true);
	}
	return (false);
}

/**
 * clearOutMsgForReuse &&
 * rejectEmptyOrForbiddenBytes &&
 * parseOptionalPrefix &&
 * skipSpaces &&
 * extractAndValidateCommand &&
 * parseParams
 */
bool	MessageParser::parse(const std::string& line, Message& outMsg) const
{
	outMsg.clear();
	if (line.empty() || hasForbiddenBytes(line))
		return (false);

	std::size_t	pos = 0;
	std::string	prefix;
	if (line[0] == ':') {
		std::size_t	spacePos = line.find(' ', 1);
		if (spacePos == std::string::npos || spacePos == 1)
			return (false);
		prefix = line.substr(1, spacePos - 1);
		pos = spacePos;
	}

	while (pos < line.size() && line[pos] == ' ')
		++pos;
	if (pos == line.size())
		return (false);

	std::size_t	end = line.find(' ', pos);
	if (end == std::string::npos)
		end = line.size();

	std::string	command = line.substr(pos, end - pos);
	if (!isValidCommand(command))
		return (false);

	outMsg.setPrefix(prefix);
	outMsg.setCommand(toUpper(command));

	pos = end;
	while (pos < line.size()) {
		while (pos < line.size() && line[pos] == ' ')
			++pos;
		if (pos == line.size())
			break ;
		if (line[pos] == ':') {
			outMsg.addParam(line.substr(pos + 1));
			break ;
		}
		if (outMsg.paramCount() == 14) {
			outMsg.addParam(line.substr(pos));
			break ;
		}
		end = line.find(' ', pos);
		if (end == std::string::npos)
			end = line.size();
		outMsg.addParam(line.substr(pos, end - pos));
		pos = end;
	}
	return (true);
}
