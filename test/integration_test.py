#!/usr/bin/env python3
"""
IRC-64 Network Exception, Load & 42 Evaluation Integration Test Suite.
Uses Python 3 standard library only and drives the real `./ircserv` binary.
"""

import os
import select
import signal
import socket
import struct
import subprocess
import sys
import time


PASSWORD = "secret"
SERVER_BIN = os.path.abspath(
    os.path.join(os.path.dirname(__file__), "..", "ircserv")
)


def pick_free_port():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


class IrcClient:
    def __init__(self, host, port, timeout=2.0):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.settimeout(timeout)
        self.sock.connect((host, port))
        self._buf = b""

    def send_raw(self, data):
        if isinstance(data, str):
            data = data.encode("utf-8")
        self.sock.sendall(data)

    def send_line(self, line, eol="\r\n"):
        self.send_raw((line + eol).encode("utf-8"))

    def recv_lines(self, expected_count=1, timeout=2.0):
        deadline = time.monotonic() + timeout
        lines = []
        while len(lines) < expected_count:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                break
            r, _, _ = select.select([self.sock], [], [], remaining)
            if not r:
                break
            chunk = self.sock.recv(4096)
            if not chunk:
                break
            self._buf += chunk
            while b"\r\n" in self._buf:
                raw, self._buf = self._buf.split(b"\r\n", 1)
                lines.append(raw.decode("utf-8", errors="replace"))
        return lines

    def recv_until_contains(self, needle, timeout=2.0):
        deadline = time.monotonic() + timeout
        collected = []
        while time.monotonic() < deadline:
            remaining = deadline - time.monotonic()
            lines = self.recv_lines(1, timeout=min(remaining, 0.3))
            if not lines:
                continue
            collected.extend(lines)
            if any(needle in line for line in lines):
                return collected
        raise AssertionError(
            "Timed out waiting for %r; received: %r" % (needle, collected)
        )

    def recv_until_eof(self, timeout=2.0):
        deadline = time.monotonic() + timeout
        data = self._buf
        self._buf = b""
        while time.monotonic() < deadline:
            remaining = deadline - time.monotonic()
            r, _, _ = select.select([self.sock], [], [], remaining)
            if not r:
                break
            chunk = self.sock.recv(4096)
            if not chunk:
                return data.decode("utf-8", errors="replace"), True
            data += chunk
        return data.decode("utf-8", errors="replace"), False

    def register(self, nick, eol="\r\n"):
        self.send_line("PASS " + PASSWORD, eol=eol)
        self.send_line("NICK " + nick, eol=eol)
        self.send_line("USER " + nick + " 0 * :" + nick + " Real", eol=eol)
        return self.recv_until_contains(" 004 " + nick + " ")

    def reset_close(self):
        """Force TCP RST via SO_LINGER(1, 0)."""
        self.sock.setsockopt(
            socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0)
        )
        self.sock.close()

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass


def start_server(port):
    if not os.path.isfile(SERVER_BIN):
        raise RuntimeError("Server binary not found: " + SERVER_BIN)
    proc = subprocess.Popen(
        [SERVER_BIN, str(port), PASSWORD],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
    )
    # Wait for server socket to listen.
    deadline = time.monotonic() + 3.0
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            err = proc.stderr.read().decode("utf-8", errors="replace")
            raise RuntimeError("Server exited early: " + err)
        try:
            probe = socket.create_connection(("127.0.0.1", port), timeout=0.2)
            probe.close()
            return proc
        except OSError:
            time.sleep(0.05)
    proc.kill()
    raise RuntimeError("Timed out waiting for server to listen")


def test_eol_compatibility(port):
    """1) RFC \\r\\n and nc bare \\n line endings both work cleanly."""
    c_lf = IrcClient("127.0.0.1", port)
    c_crlf = IrcClient("127.0.0.1", port)
    try:
        welcome = c_lf.register("ncuser", eol="\n")
        assert any(" 001 ncuser " in line for line in welcome), welcome
        c_lf.send_line("PING lf_ok", eol="\n")
        lines = c_lf.recv_until_contains("PONG")
        assert any(":lf_ok" in line for line in lines), lines

        welcome2 = c_crlf.register("rfcuser", eol="\r\n")
        assert any(" 001 rfcuser " in line for line in welcome2), welcome2
    finally:
        c_lf.close()
        c_crlf.close()


def test_partial_recv_nonblocking_and_multi_command(port):
    """2) Partial recv (nc Ctrl+D) doesn't block other clients; multi-command in 1 packet works."""
    c_part = IrcClient("127.0.0.1", port)
    c_other = IrcClient("127.0.0.1", port)
    try:
        c_other.register("other")

        # Send half of PASS command and leave incomplete while c_other communicates.
        c_part.send_raw("PA")
        time.sleep(0.05)
        c_other.send_line("PING still_fast")
        pong = c_other.recv_until_contains("PONG")
        assert any(":still_fast" in line for line in pong), pong

        # Complete PASS, NICK, USER across tiny split chunks.
        for chunk in ["SS ", "sec", "ret\r\nNI", "CK par", "tial\r\nUS", "ER partial 0 * :P\r\n"]:
            c_part.send_raw(chunk)
            time.sleep(0.02)
        welcome = c_part.recv_until_contains(" 004 partial ")
        assert any(" 001 partial " in line for line in welcome), welcome

        # Send 3 commands in one single TCP send().
        c_part.send_raw(
            "JOIN #42Gyeongsan\r\n"
            "TOPIC #42Gyeongsan :multi cmd\r\n"
            "PING burst_ok\r\n"
        )
        lines = c_part.recv_until_contains(":burst_ok")
        assert any("JOIN #42Gyeongsan" in l for l in lines), lines
        assert any("TOPIC #42Gyeongsan :multi cmd" in l for l in lines), lines
    finally:
        c_part.close()
        c_other.close()


def test_oversized_lines_and_nul_bytes(port):
    """3) >512B lines (single & split) are discarded without tail injection; NUL lines ignored."""
    c = IrcClient("127.0.0.1", port)
    peer = IrcClient("127.0.0.1", port)
    try:
        c.register("longuser")
        peer.register("watcher")
        c.send_line("JOIN #42Gyeongsan")
        c.recv_until_contains(" 366 ")
        peer.send_line("JOIN #42Gyeongsan")
        peer.recv_until_contains(" 366 ")
        c.recv_lines(1, timeout=0.3)  # peer's JOIN

        # Exact 510-byte payload + \r\n (512B wire max) succeeds.
        prefix = "PING "
        exact_token = "A" * (510 - len(prefix))
        c.send_line(prefix + exact_token)
        pong = c.recv_until_contains("PONG")
        assert any(exact_token in l for l in pong), pong

        # Single oversized line (>510 payload) is discarded safely.
        c.send_line("PING " + ("B" * 600))

        # Split 5000-byte oversized line with an injected command at the tail must NOT execute!
        c.send_raw("X" * 3000)
        time.sleep(0.03)
        c.send_raw(("Y" * 2000) + "PRIVMSG #42Gyeongsan :INJECTED\r\n")

        # Line containing embedded NUL byte is silently ignored without disconnecting.
        c.send_raw(b"PRIVMSG #42Gyeongsan :bad\x00nul\r\n")

        # Subsequent valid command still works cleanly.
        c.send_line("PING after_junk")
        pong2 = c.recv_until_contains(":after_junk")
        assert any(":after_junk" in l for l in pong2), pong2

        # Watcher must NOT have received any injected or NUL message.
        unexpected = peer.recv_lines(1, timeout=0.2)
        assert len(unexpected) == 0, "Unexpected peer messages: %r" % (unexpected,)
    finally:
        c.close()
        peer.close()


def test_quit_trailing_block_and_flush_then_close(port):
    """4) QUIT blocks trailing lines in same packet & flushes ERROR on QUIT + shutdown(SHUT_WR)."""
    alice = IrcClient("127.0.0.1", port)
    bob = IrcClient("127.0.0.1", port)
    try:
        alice.register("qalice")
        bob.register("qbob")
        alice.send_line("JOIN #qroom")
        alice.recv_until_contains(" 366 ")
        bob.send_line("JOIN #qroom")
        bob.recv_until_contains(" 366 ")
        alice.recv_lines(1, timeout=0.3)

        # Send QUIT + trailing PRIVMSG together, then half-close write side (triggers POLLIN|POLLHUP).
        alice.send_raw(
            "QUIT :clean exit\r\n"
            "PRIVMSG #qroom :zombie_msg\r\n"
        )
        alice.sock.shutdown(socket.SHUT_WR)

        # Alice must still receive ERROR :Closing Link before clean EOF!
        raw, got_eof = alice.recv_until_eof(timeout=2.0)
        assert got_eof, "Expected EOF after QUIT flush"
        assert "ERROR :Closing Link:" in raw and "(clean exit)" in raw, raw

        # Bob must receive QUIT :clean exit and NEVER receive zombie_msg.
        bob_lines = bob.recv_until_contains("QUIT :clean exit")
        assert not any("zombie_msg" in l for l in bob_lines), bob_lines
        extra = bob.recv_lines(1, timeout=0.2)
        assert len(extra) == 0, extra
    finally:
        alice.close()
        bob.close()


def test_kill_half_command_client(port):
    """5) 42 eval: killing a client mid-command leaves server healthy for other & new clients."""
    half = IrcClient("127.0.0.1", port)
    healthy = IrcClient("127.0.0.1", port)
    newcomer = None
    try:
        healthy.register("healthy")
        half.send_raw("PASS secret\r\nNICK hal")  # incomplete command, no newline!
        time.sleep(0.05)
        half.reset_close()  # abrupt RST mid-command

        time.sleep(0.05)
        healthy.send_line("PING post_half_kill")
        pong = healthy.recv_until_contains(":post_half_kill")
        assert any(":post_half_kill" in l for l in pong), pong

        newcomer = IrcClient("127.0.0.1", port)
        welcome = newcomer.register("newcomer")
        assert any(" 001 newcomer " in l for l in welcome), welcome
    finally:
        half.close()
        healthy.close()
        if newcomer is not None:
            newcomer.close()


def test_slow_client_backpressure_and_sigpipe(port):
    """6) 42 eval (^Z simulation): paused reader + channel flood doesn't hang server; resumes cleanly."""
    paused = IrcClient("127.0.0.1", port)
    flooder = IrcClient("127.0.0.1", port)
    bystander = IrcClient("127.0.0.1", port)
    try:
        # Shrink receive buffer to force kernel backpressure / POLLOUT buffering quickly.
        paused.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        paused.register("paused")
        flooder.register("flooder")
        bystander.register("bystander")

        paused.send_line("JOIN #flood")
        paused.recv_until_contains(" 366 ")
        flooder.send_line("JOIN #flood")
        flooder.recv_until_contains(" 366 ")
        paused.recv_lines(1, timeout=0.3)

        # Flood #flood with 400 messages (~120KB) while `paused` stops reading (like Ctrl+Z).
        msg_count = 400
        payload = "Z" * 280
        for i in range(msg_count):
            flooder.send_line("PRIVMSG #flood :#%04d %s" % (i, payload))

        # Bystander must remain completely responsive while server buffers for `paused`.
        bystander.send_line("PING no_hang")
        pong = bystander.recv_until_contains(":no_hang", timeout=2.0)
        assert any(":no_hang" in l for l in pong), pong

        # Resume `paused` and verify all 400 flooded messages arrive intact in order.
        received = []
        deadline = time.monotonic() + 5.0
        while len(received) < msg_count and time.monotonic() < deadline:
            batch = paused.recv_lines(50, timeout=0.3)
            for line in batch:
                if "PRIVMSG #flood :#" in line:
                    received.append(line)
        assert len(received) == msg_count, (
            "Expected %d messages, got %d" % (msg_count, len(received))
        )
        assert "#0000 " in received[0], received[0]
        assert ("#%04d " % (msg_count - 1)) in received[-1], received[-1]

        # Trigger SIGPIPE scenario: flood again, then abruptly RST `paused` mid-drain.
        for i in range(100):
            flooder.send_line("PRIVMSG #flood :sigpipe_%d %s" % (i, payload))
        paused.reset_close()
        time.sleep(0.05)

        bystander.send_line("PING survived_sigpipe")
        pong2 = bystander.recv_until_contains(":survived_sigpipe")
        assert any(":survived_sigpipe" in l for l in pong2), pong2
    finally:
        paused.close()
        flooder.close()
        bystander.close()


def test_rst_and_fd_nick_channel_invite_reuse(port):
    """7) Abrupt TCP RST propagates QUIT once and clears fd/nick/channel/invite for immediate reuse."""
    alice = IrcClient("127.0.0.1", port)
    bob = IrcClient("127.0.0.1", port)
    reused = None
    try:
        alice.register("reuse_a")
        bob.register("reuse_b")

        alice.send_line("JOIN #r1,#r2,#rsolo")
        alice.recv_until_contains(" 366 reuse_a #rsolo ")
        bob.send_line("JOIN #r1,#r2,#rvip")
        bob.recv_until_contains(" 366 reuse_b #rvip ")
        bob.send_line("MODE #rvip +i")
        bob.recv_until_contains("MODE #rvip +i")
        bob.send_line("INVITE reuse_a #rvip")
        bob.recv_until_contains(" 341 ")
        alice.recv_until_contains("INVITE reuse_a #rvip")

        # Abruptly kill alice via TCP RST.
        alice.reset_close()

        # Bob receives QUIT :Connection closed exactly once across shared channels #r1/#r2.
        bob_lines = bob.recv_until_contains("QUIT :Connection closed")
        quit_count = sum(1 for l in bob_lines if "QUIT :Connection closed" in l)
        assert quit_count == 1, bob_lines
        extra = bob.recv_lines(1, timeout=0.2)
        assert len(extra) == 0, extra

        # New client connects immediately (OS reuses fd): must start completely clean.
        reused = IrcClient("127.0.0.1", port)
        reused.send_line("JOIN #r1")
        unreg = reused.recv_until_contains(" 451 ")
        assert any(" 451 " in l for l in unreg), unreg

        # Reusing old nick "reuse_a" succeeds, #rvip invite is NOT inherited (473),
        # and #rsolo was deleted so rejoining grants @reuse_a.
        reused.register("reuse_a")
        reused.send_line("JOIN #rvip")
        denied = reused.recv_until_contains(" 473 ")
        assert any(" 473 reuse_a #rvip " in l for l in denied), denied

        reused.send_line("JOIN #rsolo")
        names = reused.recv_until_contains(" 366 reuse_a #rsolo ")
        assert any(" 353 reuse_a = #rsolo :@reuse_a" in l for l in names), names
    finally:
        alice.close()
        bob.close()
        if reused is not None:
            reused.close()


def test_concurrent_multi_client_load(port):
    """8) 20 concurrent clients connect, join #load, broadcast, and QUIT cleanly."""
    count = 20
    clients = [IrcClient("127.0.0.1", port) for _ in range(count)]
    try:
        for idx, c in enumerate(clients):
            c.register("user%02d" % idx)
            c.send_line("JOIN #load")
            c.recv_until_contains(" 366 ")

        # Drain JOIN echoes on all clients.
        for c in clients:
            c.recv_lines(count, timeout=0.1)

        clients[0].send_line("PRIVMSG #load :hello_20")
        for c in clients[1:]:
            lines = c.recv_until_contains(":hello_20", timeout=2.0)
            assert any(":hello_20" in l for l in lines), lines

        for c in clients:
            c.send_line("QUIT :load done")
        for c in clients:
            raw, got_eof = c.recv_until_eof(timeout=2.0)
            assert got_eof and "ERROR :Closing Link:" in raw, raw
    finally:
        for c in clients:
            c.close()


def main():
    port = pick_free_port()
    proc = start_server(port)
    tests = [
        ("EOL compatibility (\\r\\n and nc \\n)", test_eol_compatibility),
        ("Partial recv (non-blocking) & multi-command", test_partial_recv_nonblocking_and_multi_command),
        ("Oversized >512B lines & NUL bytes", test_oversized_lines_and_nul_bytes),
        ("QUIT trailing block & Flush-then-Close", test_quit_trailing_block_and_flush_then_close),
        ("Kill client mid-command (42 eval)", test_kill_half_command_client),
        ("Slow client backpressure (^Z) & SIGPIPE", test_slow_client_backpressure_and_sigpipe),
        ("TCP RST & fd/nick/channel/invite reuse", test_rst_and_fd_nick_channel_invite_reuse),
        ("20 concurrent clients load", test_concurrent_multi_client_load),
    ]

    failed = 0
    try:
        for name, fn in tests:
            try:
                fn(port)
                print("[PASS] " + name)
            except Exception as exc:
                failed += 1
                print("[FAIL] %s: %s" % (name, exc))

        # 9) Graceful SIGINT shutdown check (must exit cleanly with code 0).
        proc.send_signal(signal.SIGINT)
        try:
            rc = proc.wait(timeout=3.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            failed += 1
            print("[FAIL] Graceful SIGINT shutdown: timed out")
        else:
            if rc == 0:
                print("[PASS] Graceful SIGINT shutdown (exit code 0)")
            else:
                failed += 1
                print("[FAIL] Graceful SIGINT shutdown: exit code %d" % rc)
    finally:
        if proc.poll() is None:
            proc.kill()
            proc.wait()

    if failed:
        print("\nIntegration suite FAILED (%d failures)." % failed)
        sys.exit(1)
    print("\nAll %d integration scenarios PASSED!" % (len(tests) + 1))


if __name__ == "__main__":
    main()
