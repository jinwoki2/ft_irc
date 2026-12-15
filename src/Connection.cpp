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

// Extracts one complete IRC line (up to 510 payload bytes, terminated by `\r\n` or `\n`).
// Oversized lines (>510 bytes) enter `_discardingLine` mode and are drained until the next `\n`
// so tail fragments from split packets can never be parsed as injected commands.
bool Connection::extractLine(std::string& outLine)
{
    while (true) {
        std::size_t nl = _recvBuffer.find('\n');

        if (_discardingLine) {
            if (nl == std::string::npos) {
                _recvBuffer.clear();
                return false;
            }
            _recvBuffer.erase(0, nl + 1);
            _discardingLine = false;
            continue;
        }

        if (nl == std::string::npos) {
            if (_recvBuffer.size() > 511
                || (_recvBuffer.size() == 511 && _recvBuffer[510] != '\r')) {
                _recvBuffer.clear();
                _discardingLine = true;
            }
            return false;
        }

        std::size_t lineLen = (nl > 0 && _recvBuffer[nl - 1] == '\r') ? nl - 1 : nl;
        if (lineLen > 510) {
            _recvBuffer.erase(0, nl + 1);
            continue;
        }

        outLine = _recvBuffer.substr(0, lineLen);
        _recvBuffer.erase(0, nl + 1);
        return true;
    }
}
