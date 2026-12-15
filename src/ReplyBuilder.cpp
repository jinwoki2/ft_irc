#include "ReplyBuilder.hpp"
#include <cstddef>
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
//	UTF-8 Safe 512-Byte IRC Line Cap (RFC 2812 2.3)
/* ------------------------------------------------------------------------- */

static const std::size_t	MAX_IRC_PAYLOAD = 510; // 510 bytes + "\r\n" == 512 bytes

static std::size_t	utf8CharLen(unsigned char lead)
{
	if (lead < 0x80)				// 0xxxxxxx: 1-byte ASCII
		return (1);
	if ((lead & 0xE0) == 0xC0)		// 110xxxxx (mask 1110 0000 == 1100 0000): 2-byte UTF-8
		return (2);
	if ((lead & 0xF0) == 0xE0)		// 1110xxxx (mask 1111 0000 == 1110 0000): 3-byte UTF-8 (e.g. Hangul)
		return (3);
	if ((lead & 0xF8) == 0xF0)		// 11110xxx (mask 1111 1000 == 1111 0000): 4-byte UTF-8 (e.g. emoji)
		return (4);
	return (1);
}

// RFC 2812 2.3: cap outbound wire lines at 512 bytes (510 payload + CRLF) without
// splitting a multi-byte UTF-8 sequence (e.g. Korean characters or emoji).
static std::size_t	utf8SafeTruncateLen(const std::string& payload, std::size_t maxBytes)
{
	if (payload.size() <= maxBytes)
		return (payload.size());

	std::size_t	cut = maxBytes;
	// Step back over UTF-8 continuation bytes: 10xxxxxx (mask 1100 0000 == 1000 0000).
	while (cut > 0 && (static_cast<unsigned char>(payload[cut]) & 0xC0) == 0x80)
		--cut;

	if (cut < maxBytes) {
		std::size_t	charLen = utf8CharLen(static_cast<unsigned char>(payload[cut]));
		if (cut + charLen > maxBytes)
			return (cut);
	}
	return (maxBytes);
}

static std::string	finalizeLine(const std::string& payload)
{
	std::size_t	safeLen = utf8SafeTruncateLen(payload, MAX_IRC_PAYLOAD);
	std::string	result(payload, 0, safeLen);

	result += "\r\n";
	return (result);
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
	return (finalizeLine(line));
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
	return (finalizeLine("ERROR :" + reason));
}
