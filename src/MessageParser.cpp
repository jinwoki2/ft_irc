#include "MessageParser.hpp"
#include "Message.hpp"

/* ------------------------------------------------------------------------- */
//	  toUpper  
/* ------------------------------------------------------------------------- */
static bool	isLower(char c)
{
	return ('a' <= c && c <= 'z');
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

/* ------------------------------------------------------------------------- */
//	  isValidCommand
/* ------------------------------------------------------------------------- */

static bool	isLetter(char c)
{
	return (('A' <= c && c <= 'Z') || isLower(c));
}

static bool	isDigit(char c)
{
	return ('0' <= c && c <= '9');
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

/* ------------------------------------------------------------------------- */
//	  MessageParser::parse
/* ------------------------------------------------------------------------- */

static void	skipSpaces(const std::string& line, std::size_t& pos)
{
	while (pos < line.size() && line[pos] == ' ')
		++pos;
}

static bool	hasForbiddenBytes(const std::string& line)
{
	for (std::string::const_iterator it = line.begin(); it != line.end(); ++it) {
		if (*it == '\0' || *it == '\r' || *it == '\n')
			return (true);
	}
	return (false);
}

static std::string	extractToken(const std::string& line, std::size_t& pos)
{
	std::size_t	end = line.find(' ', pos);

	if (end == std::string::npos)
		end = line.size();

	std::string	token = line.substr(pos, end - pos);
	pos = end;
	return (token);
}

static bool	parseOptionalPrefix(const std::string& line, std::size_t& pos, std::string& outPrefix)
{
	if (line[0] != ':')
		return (true);

	std::size_t	spacePos = line.find(' ', 1);
	if (spacePos == std::string::npos || spacePos == 1)
		return (false);

	outPrefix = line.substr(1, spacePos - 1);
	pos = spacePos;
	return (true);
}

static bool	parseCommand(const std::string& line, std::size_t& pos, std::string& outCommand)
{
	skipSpaces(line, pos);
	if (pos == line.size())
		return (false);

	std::string	token = extractToken(line, pos);
	if (!isValidCommand(token))
		return (false);

	outCommand = toUpper(token);
	return (true);
}

static void	parseParams(const std::string& line, std::size_t& pos, Message& outMsg)
{
	while (pos < line.size()) {
		skipSpaces(line, pos);
		if (pos == line.size())
			return ;
		if (line[pos] == ':') {
			outMsg.addParam(line.substr(pos + 1));
			return ;
		}
		if (outMsg.paramCount() == 14) {
			outMsg.addParam(line.substr(pos));
			return ;
		}
		outMsg.addParam(extractToken(line, pos));
	}
}

bool	MessageParser::parse(const std::string& line, Message& outMsg) const
{
	std::size_t	pos = 0;
	std::string	prefix;
	std::string	command;

	outMsg.clear();
	if (line.empty() || hasForbiddenBytes(line))
		return (false);
	if (!parseOptionalPrefix(line, pos, prefix) ||
		!parseCommand(line, pos, command))
		return (false);

	outMsg.setPrefix(prefix);
	outMsg.setCommand(command);
	parseParams(line, pos, outMsg);
	return (true);
}
