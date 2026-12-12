#include "Connection.hpp"

Connection::Connection(int fd, const std::string& host)
    : _fd(fd), _host(host), _recvBuffer(), _sendBuffer(),
      _closingAfterFlush(false), _discardingLine(false)
{
}

Connection::~Connection()
{
}

int Connection::getFd() const
{
    return _fd;
}

const std::string& Connection::getHost() const
{
    return _host;
}

std::string& Connection::getRecvBuffer()
{
    return _recvBuffer;
}

std::string& Connection::getSendBuffer()
{
    return _sendBuffer;
}

void Connection::markClosingAfterFlush()
{
    _closingAfterFlush = true;
}

bool Connection::isClosingAfterFlush() const
{
    return _closingAfterFlush;
}

void Connection::setDiscardingLine(bool discarding)
{
    _discardingLine = discarding;
}

bool Connection::isDiscardingLine() const
{
    return _discardingLine;
}
