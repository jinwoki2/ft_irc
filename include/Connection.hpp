#ifndef CONNECTION_HPP
#define CONNECTION_HPP

#include <string>

class Connection
{
private:
    int         _fd;
    std::string _host;
    std::string _recvBuffer;
    std::string _sendBuffer;
    bool        _closingAfterFlush;
    bool        _discardingLine;

public:
    explicit Connection(int fd, const std::string& host = "localhost");
    ~Connection();

    int getFd() const;
    const std::string& getHost() const;

    std::string& getRecvBuffer();
    std::string& getSendBuffer();

    void markClosingAfterFlush();
    bool isClosingAfterFlush() const;

    void setDiscardingLine(bool discarding);
    bool isDiscardingLine() const;

    bool extractLine(std::string& outLine);
};

#endif
