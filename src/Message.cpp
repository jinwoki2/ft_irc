#include <string>
#include "Message.hpp"

const std::string&	Message::getPrefix(void) const
{
	return (this->_prefix);
}

void	Message::setPrefix(const std::string& prefix)
{
	this->_prefix = prefix;
}

const std::string&	Message::getCommand(void) const
{
	return (this->_command);
}

void	Message::setCommand(const std::string& command)
{
	this->_command = command;
}

const std::vector<std::string>&	Message::getParams(void) const
{
	return (this->_params);
}

std::size_t	Message::paramCount(void) const
{
	return (this->_params.size());
}

void	Message::addParam(const std::string& param)
{
	this->_params.push_back(param);
}

const std::string&	Message::getParam(std::size_t idx) const
{
	return (this->_params.at(idx));
}

void	Message::clear(void)
{
	this->_prefix.clear();
	this->_command.clear();
	this->_params.clear();
}
