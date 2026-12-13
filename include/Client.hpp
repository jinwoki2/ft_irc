#ifndef CLIENT_HPP
# define CLIENT_HPP

# include <string>

class Client
{
private:
	int			_fd;
	std::string	_host;
	std::string	_nickname;
	std::string	_username;
	std::string	_realname;
	bool		_passAccepted;
	bool		_hasNick;
	bool		_hasUser;
	bool		_capNegotiating;
	bool		_registered;
	bool		_invisible;

public:
	Client(int fd, const std::string& host);

	int					getFd(void) const;
	const std::string&	getHost(void) const;
	const std::string&	getNickname(void) const;
	const std::string&	getUsername(void) const;
	const std::string&	getRealname(void) const;
	std::string			getPrefix(void) const;

	bool	isRegistered(void) const;
	bool	isCapNegotiating(void) const;
	bool	isInvisible(void) const;

	void	setCapNegotiating(bool active);
	void	setInvisible(bool invisible);
	void	acceptPassword(void);
	void	setNickname(const std::string& nick);
	// Nothrow nickname replacement via swap (for strong exception safety).
	void	swapNickname(std::string& nick);
	void	setUserInfo(const std::string& user, const std::string& realname);
	bool	tryCompleteRegistration(void);
};

#endif /* CLIENT_HPP */
