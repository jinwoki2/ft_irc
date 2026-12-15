#include "CppUTest/TestHarness.h"
#include <string>
#include <vector>
#include "Connection.hpp"
#include "IProtocol.hpp"
#include "ISender.hpp"
#include "Server.hpp"

namespace
{
	// Minimal IProtocol Test Double used to construct Server without IrcProtocol.
	class SpyProtocol : public IProtocol
	{
	public:
		ISender*	sender;

		SpyProtocol(void) : sender(NULL) {}
		virtual ~SpyProtocol(void) {}

		virtual void	setSender(ISender* s) { this->sender = s; }
		virtual void	onConnect(int fd, const std::string& host)
		{
			(void)fd;
			(void)host;
		}
		virtual void	onMessage(int fd, const std::string& line)
		{
			(void)fd;
			(void)line;
		}
		virtual void	onDisconnect(int fd) { (void)fd; }
	};
}

TEST_GROUP(ServerPart)
{
	void	setup() {}
	void	teardown() {}
};

// Connection — Initial State & Lifecycle Flags (Z / O)

TEST(ServerPart, ConnectionInitializesDefaultsAndTracksLifecycleFlags)
{
	Connection	defaultConn(4);
	LONGS_EQUAL(4, defaultConn.getFd());
	STRCMP_EQUAL("localhost", defaultConn.getHost().c_str());
	CHECK_TRUE(defaultConn.getRecvBuffer().empty());
	CHECK_TRUE(defaultConn.getSendBuffer().empty());
	CHECK_FALSE(defaultConn.isClosingAfterFlush());
	CHECK_FALSE(defaultConn.isDiscardingLine());

	Connection	customConn(7, "127.0.0.1");
	LONGS_EQUAL(7, customConn.getFd());
	STRCMP_EQUAL("127.0.0.1", customConn.getHost().c_str());

	customConn.markClosingAfterFlush();
	CHECK_TRUE(customConn.isClosingAfterFlush());

	customConn.setDiscardingLine(true);
	CHECK_TRUE(customConn.isDiscardingLine());
	customConn.setDiscardingLine(false);
	CHECK_FALSE(customConn.isDiscardingLine());
}

// Connection::extractLine — RFC \r\n, nc \n, Multiple Lines & Empty Lines (O / M)

TEST(ServerPart, ExtractLineSupportsCrLfBareLfMultipleLinesAndEmptyLines)
{
	Connection	conn(4);
	std::string	line;

	// Empty buffer and incomplete chunk return false without losing buffered bytes.
	CHECK_FALSE(conn.extractLine(line));
	conn.getRecvBuffer().append("PING no_eol");
	CHECK_FALSE(conn.extractLine(line));
	STRCMP_EQUAL("PING no_eol", conn.getRecvBuffer().c_str());

	// Complete buffer with mixed \r\n, bare \n, empty line, and mid-line \r (left for parser).
	conn.getRecvBuffer().clear();
	conn.getRecvBuffer().append("PASS secret\r\nNICK alice\n\r\nPING a\rb\r\n");

	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("PASS secret", line.c_str());

	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("NICK alice", line.c_str());

	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("", line.c_str());

	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("PING a\rb", line.c_str());

	CHECK_FALSE(conn.extractLine(line));
	CHECK_TRUE(conn.getRecvBuffer().empty());
}

// Connection::extractLine — Partial Recv & Split \r / \n Across Chunks (M / B)

TEST(ServerPart, ExtractLineReassemblesPartialChunksAndSplitCrLf)
{
	Connection	conn(4);
	std::string	line;

	const char*	chunks[] = { "PA", "SS ", "sec", "ret", "\r" };
	for (std::size_t i = 0; i < sizeof(chunks) / sizeof(chunks[0]); ++i) {
		conn.getRecvBuffer().append(chunks[i]);
		CHECK_FALSE(conn.extractLine(line));
	}

	// Trailing '\n' arrives in the next chunk after '\r': trailing '\r' must still be stripped.
	conn.getRecvBuffer().append("\n");
	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("PASS secret", line.c_str());
	CHECK_FALSE(conn.extractLine(line));
}

// Connection::extractLine — 512B Exact Boundary & Oversized Tail-Injection Defense (B / E)

TEST(ServerPart, ExtractLineEnforces510BytePayloadLimitAndPreventsTailInjection)
{
	Connection	conn(4);
	std::string	line;

	// Exact 510-byte payload split right between '\r' (byte 511) and '\n' (byte 512) succeeds!
	std::string	exact510(510, 'A');
	conn.getRecvBuffer().append(exact510);
	conn.getRecvBuffer().append("\r");
	CHECK_FALSE(conn.extractLine(line));
	CHECK_FALSE(conn.isDiscardingLine());

	conn.getRecvBuffer().append("\n");
	CHECK_TRUE(conn.extractLine(line));
	UNSIGNED_LONGS_EQUAL(510, line.size());
	STRCMP_EQUAL(exact510.c_str(), line.c_str());

	// Exact 510-byte payload with bare '\n' (511B wire) also succeeds.
	conn.getRecvBuffer().append(exact510 + "\n");
	CHECK_TRUE(conn.extractLine(line));
	UNSIGNED_LONGS_EQUAL(510, line.size());

	// Single 511-byte oversized line is discarded; subsequent valid line is extracted cleanly.
	conn.getRecvBuffer().append(std::string(511, 'B') + "\r\nPING ok\r\n");
	CHECK_TRUE(conn.extractLine(line));
	STRCMP_EQUAL("PING ok", line.c_str());

	// Split 5000-byte oversized line enters discarding mode and drops tail command injection!
	conn.getRecvBuffer().append(std::string(600, 'X'));
	CHECK_FALSE(conn.extractLine(line));
	CHECK_TRUE(conn.isDiscardingLine());
	CHECK_TRUE(conn.getRecvBuffer().empty());

	conn.getRecvBuffer().append(std::string(400, 'Y') + "PRIVMSG #42Gyeongsan :INJECTED\r\nPING safe\r\n");
	CHECK_TRUE(conn.extractLine(line));
	CHECK_FALSE(conn.isDiscardingLine());
	STRCMP_EQUAL("PING safe", line.c_str());
	CHECK_FALSE(conn.extractLine(line));
}

// Server — ISender* Interface Safety & Clean RAII Destruction Without run() (I / E)

TEST(ServerPart, ServerISenderSafelyIgnoresUnknownFdAndDestructsCleanly)
{
	SpyProtocol	spyProtocol;
	Server		server(6667, spyProtocol);
	ISender*	sender = &server;

	// Calls through ISender* base pointer for unknown fd / empty data must be safe no-ops.
	sender->send(999, "hello\r\n");
	sender->send(4, "");
	sender->close(999);
}
