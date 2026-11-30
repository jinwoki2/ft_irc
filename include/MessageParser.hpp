#ifndef MESSAGEPARSER_HPP
# define MESSAGEPARSER_HPP

# include <string>

class Message;

class MessageParser
{
private:
	
public:
	bool	parse(const std::string& line, Message& outMsg) const;


};


#endif /* MESSAGEPARSER_HPP */