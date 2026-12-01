#include "ReplyBuilder.hpp"
#include "Client.hpp"
#include "NumericCode.hpp"

/* ------------------------------------------------------------------------- */
//	formatThreeDigitCode
/* ------------------------------------------------------------------------- */

static std::string	formatThreeDigitCode(int code)
{
	std::string	digits(3, '0');

	digits[0] = static_cast<char>('0' + (code / 100) % 10);
	digits[1] = static_cast<char>('0' + (code / 10) % 10);
	digits[2] = static_cast<char>('0' + code % 10);
	return (digits);
}

/* ------------------------------------------------------------------------- */
//	formatLine
/* ------------------------------------------------------------------------- */

static std::string	formatLine(const std::string& prefix,
							   const std::string& cmd,
							   const std::vector<std::string>& params,
							   const std::string& trailing)
{
	std::string	line;

	line += ":";
	line += prefix;
	line += " ";
	line += cmd;
	for (std::vector<std::string>::const_iterator it = params.begin();
		 it != params.end(); ++it)
	{
		line += " ";
		line += *it;
	}
	if (!trailing.empty()) {
		line += " :";
		line += trailing;
	}
	line += "\r\n";
	return (line);
}

/* ------------------------------------------------------------------------- */
//	ReplyBuilder
/* ------------------------------------------------------------------------- */

ReplyBuilder::ReplyBuilder(const std::string& serverName)
	: _serverName(serverName)
{
}

std::string	ReplyBuilder::buildNumeric(const std::string& target,
									   int code,
									   const std::vector<std::string>& params,
									   const std::string& trailing) const
{
	std::vector<std::string>	allParams;

	allParams.reserve(params.size() + 1);
	allParams.push_back(target.empty() ? "*" : target);
	allParams.insert(allParams.end(), params.begin(), params.end());
	return (formatLine(this->_serverName, formatThreeDigitCode(code), allParams, trailing));
}

std::vector<std::string>	ReplyBuilder::buildWelcome(const Client& client,
													   const std::string& createdAt) const
{
	const std::string&			nick = client.getNickname();
	std::vector<std::string>	noParams;
	std::vector<std::string>	lines;

	lines.reserve(4);
	lines.push_back(this->buildNumeric(
		nick, RPL_WELCOME, noParams,
		"Welcome to the Internet Relay Network " + client.getPrefix()));
	lines.push_back(this->buildNumeric(
		nick, RPL_YOURHOST, noParams,
		"Your host is " + this->_serverName + ", running version 1.0"));
	lines.push_back(this->buildNumeric(
		nick, RPL_CREATED, noParams,
		"This server was created " + createdAt));

	std::vector<std::string>	myInfoParams;
	myInfoParams.push_back(this->_serverName);
	myInfoParams.push_back("1.0");
	myInfoParams.push_back("o");
	myInfoParams.push_back("itkol");
	lines.push_back(this->buildNumeric(nick, RPL_MYINFO, myInfoParams, ""));
	return (lines);
}

std::string	ReplyBuilder::buildEvent(const std::string& prefix,
									 const std::string& cmd,
									 const std::vector<std::string>& params,
									 const std::string& trailing) const
{
	return (formatLine(prefix, cmd, params, trailing));
}

std::string	ReplyBuilder::buildError(const std::string& reason) const
{
	return ("ERROR :" + reason + "\r\n");
}
