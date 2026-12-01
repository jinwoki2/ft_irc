#ifndef REPLYBUILDER_HPP
# define REPLYBUILDER_HPP

# include <string>
# include <vector>

class Client;

class ReplyBuilder
{
private:
	std::string	_serverName;

public:
	explicit ReplyBuilder(const std::string& serverName);

	std::string					buildNumeric(const std::string& target,
											 int code,
											 const std::vector<std::string>& params,
											 const std::string& trailing) const;
	std::vector<std::string>	buildWelcome(const Client& client,
											 const std::string& createdAt) const;
	std::string					buildEvent(const std::string& prefix,
										   const std::string& cmd,
										   const std::vector<std::string>& params,
										   const std::string& trailing) const;
	std::string					buildError(const std::string& reason) const;
};

#endif /* REPLYBUILDER_HPP */
