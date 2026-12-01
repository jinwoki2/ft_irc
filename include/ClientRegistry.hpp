#ifndef CLIENTREGISTRY_HPP
# define CLIENTREGISTRY_HPP

# include <map>
# include <string>

class Client;

class ClientRegistry
{
private:
	std::map<int, Client*>		_byFd;
	std::map<std::string, int>	_fdByNormNick;

	ClientRegistry(const ClientRegistry&);
	ClientRegistry&	operator=(const ClientRegistry&);

public:
	ClientRegistry(void);
	~ClientRegistry(void);

	Client&	create(int fd, const std::string& host);
	void	remove(int fd);
	Client*	findByFd(int fd) const;
	Client*	findByNick(const std::string& nick) const;
	void	updateNick(Client& client, const std::string& newNick);
	bool	isNickInUse(const std::string& nick) const;
};

#endif /* CLIENTREGISTRY_HPP */
