#!/usr/bin/env python3
"""
IRC-64 Network Exception, Load & 42 Evaluation Integration Test Suite.
Uses Python 3 standard library only and drives the real `./ircserv` binary.
"""

from concurrent.futures import ThreadPoolExecutor
import os
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import time


PASSWORD = "secret"
VALGRIND_LOG = "integration_valgrind.log"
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
    def __init__(self, host, port, timeout=5.0, rcvbuf=None):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if rcvbuf is not None:
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        self.sock.settimeout(timeout)
        self.sock.connect((host, port))
        self._buf = b""

    def send_raw(self, data):
        if isinstance(data, str):
            data = data.encode("utf-8")
        self.sock.sendall(data)

    def send_line(self, line, eol="\r\n"):
        self.send_raw((line + eol).encode("utf-8"))

    def recv_raw_lines(self, expected_count=1, timeout=2.0):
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
                lines.append(raw + b"\r\n")
        return lines

    def recv_lines(self, expected_count=1, timeout=2.0):
        return [
            raw[:-2].decode("utf-8", errors="replace")
            for raw in self.recv_raw_lines(expected_count, timeout)
        ]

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
    with open(VALGRIND_LOG, "wb") as log:
        proc = subprocess.Popen(
            ["valgrind", "--leak-check=full", "--show-leak-kinds=all",
             "--errors-for-leak-kinds=all", "--error-exitcode=97",
             "--track-fds=yes", "--log-fd=2", SERVER_BIN, str(port), PASSWORD],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=log,
            close_fds=True,
        )
    # Wait for server socket to listen.
    deadline = time.monotonic() + 10.0
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            with open(VALGRIND_LOG, errors="replace") as log:
                err = log.read()
            raise RuntimeError("Server exited early: " + err)
        try:
            probe = socket.create_connection(("127.0.0.1", port), timeout=0.2)
            probe.close()
            return proc
        except OSError:
            time.sleep(0.05)
    proc.kill()
    proc.wait()
    raise RuntimeError("Timed out waiting for server to listen")


def test_eol_compatibility(port):
    """1) RFC \\r\\n and nc bare \\n line endings both work cleanly."""
    c_lf = IrcClient("127.0.0.1", port)
    c_crlf = IrcClient("127.0.0.1", port)
    c_mixed = IrcClient("127.0.0.1", port)
    try:
        for c, nick, eol in ((c_lf, "ncuser", "\n"), (c_crlf, "rfcuser", "\r\n"),
                             (c_mixed, "mixeduser", "\r\n")):
            c.send_line("CAP LS 302", eol=eol)
            cap = c.recv_until_contains(" CAP ")
            assert any(" CAP " in line and " LS " in line for line in cap), cap
            c.send_line("PASS " + PASSWORD, eol=eol)
            c.send_line("NICK " + nick, eol="\n" if c is c_mixed else eol)
            c.send_line("USER " + nick + " 0 * :" + nick + " Real", eol=eol)
            c.send_line("CAP END", eol=eol)
            welcome = c.recv_until_contains(" 004 " + nick + " ")
            for code in ("001", "002", "003", "004"):
                assert any(" %s %s " % (code, nick) in line for line in welcome), welcome
        c_lf.send_line("PING lf_ok", eol="\n")
        lines = c_lf.recv_until_contains("PONG")
        assert any(":lf_ok" in line for line in lines), lines

    finally:
        c_lf.close()
        c_crlf.close()
        c_mixed.close()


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
        for chunk in ["S", "S ", "sec", "ret\r", "\nNI", "CK par", "tial\r\nUS", "ER partial 0 * :P\r"]:
            c_part.send_raw(chunk)
            time.sleep(0.02)
        assert not any(" 001 " in l for l in c_part.recv_lines(1, timeout=0.1)), "Premature registration"
        c_part.send_raw("\n")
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
        assert any(" PONG " in l and l.endswith(":burst_ok") for l in lines), lines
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

        # Exact 510-byte incoming payload + \r\n (512B wire max) is accepted,
        # and outbound PONG is capped at 512B wire bytes per RFC 2812 2.3 (IRC-70).
        prefix = "PING "
        exact_token = "A" * (510 - len(prefix))
        c.send_line(prefix + exact_token)
        pong = c.recv_until_contains("PONG")
        assert any(
            l.startswith(":irc.ft.42 PONG irc.ft.42 :AAAA") and len(l) + 2 == 512
            for l in pong
        ), pong

        # Single oversized line (>510 payload) is discarded safely.
        c.send_line("PING " + ("B" * 600))
        c.send_line("PING " + ("C" * 506))  # 513 bytes including CRLF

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
        assert sum(" PONG " in l for l in pong2) == 1, pong2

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

        # Send QUIT + trailing PRIVMSG together, then half-close write side.
        alice.send_raw(
            "QUIT :clean exit\r\n"
            "PRIVMSG #qroom :zombie_msg\r\n"
        )
        alice.sock.shutdown(socket.SHUT_WR)

        # Alice must still receive ERROR :Closing Link before clean EOF!
        raw, got_eof = alice.recv_until_eof(timeout=2.0)
        assert got_eof, "Expected EOF after QUIT flush"
        assert "ERROR :Closing Link:" in raw and "(clean exit)" in raw, raw
        assert raw.endswith("\r\n"), raw

        # Bob must receive QUIT :clean exit and NEVER receive zombie_msg.
        bob_lines = bob.recv_until_contains("QUIT :clean exit")
        assert not any("zombie_msg" in l for l in bob_lines), bob_lines
        assert sum(" QUIT :clean exit" in l for l in bob_lines) == 1, bob_lines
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
    joined = None
    try:
        healthy.register("healthy")
        half.send_raw("PASS secret\r\nNICK hal")  # incomplete command, no newline!
        time.sleep(0.05)
        half.reset_close()  # abrupt RST mid-command

        time.sleep(0.05)
        healthy.send_line("PING post_half_kill")
        pong = healthy.recv_until_contains(":post_half_kill")
        assert any(":post_half_kill" in l for l in pong), pong

        # A registered client sharing a channel must also propagate QUIT on RST.
        joined = IrcClient("127.0.0.1", port)
        joined.register("midkill")
        healthy.send_line("JOIN #midkill")
        healthy.recv_until_contains(" 366 ")
        joined.send_line("JOIN #midkill")
        joined.recv_until_contains(" 366 ")
        healthy.recv_until_contains("JOIN #midkill")
        joined.send_raw("JOIN #unfinished")
        time.sleep(0.05)
        joined.reset_close()
        lines = healthy.recv_until_contains(" QUIT ")
        lines += healthy.recv_lines(1, timeout=0.2)
        assert sum(l.startswith(":midkill!") and " QUIT " in l for l in lines) == 1, lines

        newcomer = IrcClient("127.0.0.1", port)
        welcome = newcomer.register("newcomer")
        assert any(" 001 newcomer " in l for l in welcome), welcome
    finally:
        half.close()
        healthy.close()
        if newcomer is not None:
            newcomer.close()
        if joined is not None:
            joined.close()


def tcp_entry(pid, local_port, remote_port):
    """Linux TCP table: return established socket inode, tx and rx queue bytes."""
    for family in ("tcp", "tcp6"):
        with open("/proc/%d/net/%s" % (pid, family)) as f:
            next(f)
            for line in f:
                fields = line.split()
                if (fields[3] == "01" and int(fields[1].split(":")[-1], 16) == local_port
                        and int(fields[2].split(":")[-1], 16) == remote_port):
                    tx, rx = (int(v, 16) for v in fields[4].split(":"))
                    return int(fields[9]), tx, rx
    raise AssertionError("Established TCP socket %d -> %d not found" % (local_port, remote_port))


def server_fd(pid, port, peer_port):
    inode, _, _ = tcp_entry(pid, port, peer_port)
    base = "/proc/%d/fd" % pid
    for fd in os.listdir(base):
        try:
            if os.readlink(os.path.join(base, fd)) == "socket:[%d]" % inode:
                return int(fd)
        except FileNotFoundError:
            continue
    raise AssertionError("Server has no fd for connected socket inode %d" % inode)


def flood_until_backpressure(paused, flooder, bystander, port, pid, label, payload):
    """Use PONG as a processing barrier; estimate pending output assuming no drops."""
    count = 0
    sent_bytes = 0
    peer_port = paused.sock.getsockname()[1]
    while count < 65536:
        stop = min(count + 512, 65536)
        wire = "".join("PRIVMSG #flood :%s%06d %s\r\n" % (label, i, payload)
                       for i in range(count, stop))
        flooder.send_raw(wire)
        sent_bytes += len(wire.encode("ascii"))
        count = stop
        flooder.send_line("PING flood_%d" % count)
        flooder.recv_until_contains(":flood_%d" % count, timeout=5)
        bystander.send_line("PING live_%d" % count)
        bystander.recv_until_contains(":live_%d" % count)
        _, tx, _ = tcp_entry(pid, port, peer_port)
        _, _, rx = tcp_entry(os.getpid(), peer_port, port)
        if tx > 0 and sent_bytes > tx + rx + 65536:
            print("       %s: %d messages; Send-Q=%d, Recv-Q=%d, minimum backlog=%d bytes" %
                  (label, count, tx, rx, sent_bytes - tx - rx))
            return count
    raise AssertionError("Backpressure not reproduced within 65536 messages")


def test_slow_client_backpressure_and_sigpipe(port, pid):
    """6) 42 eval (^Z simulation): paused reader + channel flood doesn't hang server; resumes cleanly."""
    paused = IrcClient("127.0.0.1", port, rcvbuf=4096)
    paused2 = None
    flooder = IrcClient("127.0.0.1", port)
    bystander = IrcClient("127.0.0.1", port)
    try:
        paused.register("paused")
        flooder.register("flooder")
        bystander.register("bystander")

        paused.send_line("JOIN #flood")
        paused.recv_until_contains(" 366 ")
        flooder.send_line("JOIN #flood")
        flooder.recv_until_contains(" 366 ")
        paused.recv_lines(1, timeout=0.3)

        # Flood until the kernel queues cannot account for all processed data.
        paused.send_line("PING flood_ready")
        paused.recv_until_contains(":flood_ready")
        payload = "Z" * 360
        msg_count = flood_until_backpressure(paused, flooder, bystander, port, pid, "data_", payload)

        # Resume reading and verify every message, in order, up to the PONG marker.
        paused.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1024 * 1024)
        paused.send_line("PING drain_complete")
        lines = paused.recv_until_contains(":drain_complete", timeout=60)
        received = [l for l in lines if " PRIVMSG #flood :" in l]
        assert len(received) == msg_count, (
            "Expected %d messages, got %d" % (msg_count, len(received))
        )
        for i, line in enumerate(received):
            assert line.startswith(":flooder!") and line.split(" ", 1)[1] == (
                "PRIVMSG #flood :data_%06d %s" % (i, payload)), (i, line)
        paused.send_line("PING after_drain")
        assert not any(" PRIVMSG " in l for l in paused.recv_until_contains(":after_drain"))

        # Repeat with a fresh small receive window, then reset while output is pending.
        paused.send_line("QUIT :drained")
        _, got_eof = paused.recv_until_eof()
        assert got_eof
        flooder.recv_until_contains(" QUIT :drained")
        paused2 = IrcClient("127.0.0.1", port, rcvbuf=4096)
        paused2.register("paused2")
        paused2.send_line("JOIN #flood")
        paused2.recv_until_contains(" 366 ")
        paused2.send_line("PING rst_ready")
        paused2.recv_until_contains(":rst_ready")
        flood_until_backpressure(paused2, flooder, bystander, port, pid, "rst_", payload)
        paused2.reset_close()
        flooder.send_line("PRIVMSG #flood :after_reset")
        flooder.recv_until_contains(" QUIT ")

        bystander.send_line("PING survived_sigpipe")
        pong2 = bystander.recv_until_contains(":survived_sigpipe")
        assert any(":survived_sigpipe" in l for l in pong2), pong2
    finally:
        paused.close()
        if paused2 is not None:
            paused2.close()
        flooder.close()
        bystander.close()


def test_rst_and_fd_nick_channel_invite_reuse(port, pid):
    """7) Abrupt TCP RST propagates QUIT once and clears fd/nick/channel/invite for immediate reuse."""
    alice = IrcClient("127.0.0.1", port)
    bob = IrcClient("127.0.0.1", port)
    reused = None
    witness = None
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
        old_fd = server_fd(pid, port, alice.sock.getsockname()[1])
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
        assert server_fd(pid, port, reused.sock.getsockname()[1]) == old_fd, "FD reuse not reproduced"

        # Reusing old nick "reuse_a" succeeds, #rvip invite is NOT inherited (473),
        # and #rsolo was deleted so rejoining grants @reuse_a.
        reused.register("reuse_a")
        witness = IrcClient("127.0.0.1", port)
        witness.register("witness")
        for channel in ("#r1", "#r2"):
            witness.send_line("JOIN " + channel)
            lines = witness.recv_until_contains(" 366 witness " + channel + " ")
            names = [n.lstrip("@+%&~") for l in lines
                     if " 353 witness " in l and " " + channel + " :" in l
                     for n in l.split(" :", 1)[1].split()]
            assert "reuse_b" in names and "witness" in names and "reuse_a" not in names, names
            bob.send_line("PRIVMSG " + channel + " :stale_check")
            witness.recv_until_contains("PRIVMSG " + channel + " :stale_check")
        reused.send_line("PING no_stale_membership")
        lines = reused.recv_until_contains(":no_stale_membership")
        lines += reused.recv_lines(1, timeout=0.2)
        assert not any(" PRIVMSG " in l for l in lines), lines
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
        if witness is not None:
            witness.close()


def test_concurrent_multi_client_load(port):
    """8) 20 concurrent clients connect, join #load, broadcast, and QUIT cleanly."""
    count = 20
    clients = [None] * count
    try:
        def connect(idx):
            c = IrcClient("127.0.0.1", port)
            clients[idx] = c
            c.register("user%02d" % idx)
            c.send_line("JOIN #load")
            c.recv_until_contains(" 366 ")

        with ThreadPoolExecutor(max_workers=count) as pool:
            list(pool.map(connect, range(count)))

        # Drain JOIN echoes on all clients.
        for c in clients:
            c.send_line("PING load_ready")
            c.recv_until_contains(":load_ready")

        # Every active client sends once; verify each other client's exact message.
        for round_no, active in enumerate((range(count), range(5, count))):
            for i in active:
                clients[i].send_line("PRIVMSG #load :hello_%d_%02d" % (round_no, i))
            for i in active:
                lines = clients[i].recv_lines(len(active) - 1, timeout=10)
                lines += clients[i].recv_lines(1, timeout=0.2)
                expected = sorted(("user%02d" % j, "hello_%d_%02d" % (round_no, j)) for j in active if i != j)
                received = sorted((l.split("!", 1)[0].lstrip(":"), l.split(" PRIVMSG #load :", 1)[1])
                                  for l in lines if " PRIVMSG #load :" in l)
                assert received == expected, (i, received)

            # Five clients leave after the first round; the rest keep communicating.
            leaving = range(5) if len(active) == count else active
            for i in leaving:
                clients[i].send_line("QUIT :load done")
            for i in leaving:
                raw, got_eof = clients[i].recv_until_eof(timeout=5.0)
                assert got_eof and "ERROR :Closing Link:" in raw, raw
            if len(active) == count:
                for i in range(5, count):
                    lines = clients[i].recv_lines(5, timeout=5.0)
                    quits = sorted(l.split("!", 1)[0].lstrip(":") for l in lines if " QUIT " in l)
                    assert quits == ["user%02d" % j for j in range(5)], lines
    finally:
        for c in clients:
            if c is not None:
                c.close()


def test_rfc512_outbound_and_multiline_names(port):
    """9) IRC-70: Outbound <=512B UTF-8 safe PRIVMSG/NOTICE & multi-line 353 NAMES."""
    alice = IrcClient("127.0.0.1", port)
    bob = IrcClient("127.0.0.1", port)
    crowd = []
    latecomer = None
    try:
        alice.register("alice512")
        bob.register("bob512")
        alice.send_line("JOIN #42Gyeongsan")
        alice.recv_until_contains(" 366 ")
        bob.send_line("JOIN #42Gyeongsan")
        bob.recv_until_contains(" 366 ")
        alice.recv_lines(1, timeout=0.5)  # drain bob JOIN echo

        # 1) ASCII & Korean UTF-8 PRIVMSG/NOTICE pushed past 512B by relayed prefix.
        ascii_480 = "A" * 480
        korean_480 = "가" * 160  # 480 UTF-8 bytes (< 510B incoming)
        for cmd in (
            "PRIVMSG bob512 :" + ascii_480,
            "PRIVMSG #42Gyeongsan :" + korean_480,
            "NOTICE bob512 :" + ascii_480,
            "NOTICE #42Gyeongsan :" + korean_480,
        ):
            assert len(cmd.encode("utf-8")) <= 510
            alice.send_line(cmd)
            raw_lines = bob.recv_raw_lines(1, timeout=2.0)
            assert len(raw_lines) == 1, raw_lines
            wire = raw_lines[0]
            assert wire.endswith(b"\r\n"), wire
            assert len(wire) <= 512, "Exceeded 512B: %d" % len(wire)
            # Must decode cleanly with strict UTF-8 (no split multi-byte sequence).
            decoded = wire.decode("utf-8", errors="strict")
            assert "alice512!" in decoded, decoded

        # 2) 55 clients with 9-char nicks in #bignames -> multiple 353 lines <= 512B + 1x 366.
        count = 55
        crowd = [IrcClient("127.0.0.1", port) for _ in range(count)]
        for idx, c in enumerate(crowd):
            c.register("usr0000%02d" % idx)
            c.send_line("JOIN #bignames")
            c.recv_until_contains(" 366 ", timeout=5.0)

        # Drain pending JOIN echoes on crowd[0] before issuing NAMES.
        crowd[0].send_line("PING names_ready")
        crowd[0].recv_until_contains(":names_ready", timeout=5.0)

        crowd[0].send_line("NAMES #bignames")
        raw_replies = []
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            batch = crowd[0].recv_raw_lines(1, timeout=0.3)
            if not batch:
                continue
            raw_replies.extend(batch)
            if any(b" 366 " in r for r in batch):
                break

        lines_353 = [r for r in raw_replies if b" 353 " in r]
        lines_366 = [r for r in raw_replies if b" 366 " in r]
        assert len(lines_353) >= 2, "Expected split 353 replies, got %d" % len(lines_353)
        assert len(lines_366) == 1, "Expected single 366, got %d" % len(lines_366)

        seen = []
        for raw in lines_353:
            assert len(raw) <= 512 and raw.endswith(b"\r\n"), len(raw)
            text = raw[:-2].decode("utf-8", errors="strict")
            names_part = text.split(" :", 1)[1]
            seen.extend(names_part.split(" "))

        assert len(seen) == count, "Expected %d members, got %d" % (count, len(seen))
        assert len(set(seen)) == count, "Duplicate nicknames in 353 replies"
        assert "@usr000000" in seen, seen

        # 3) 56th client JOINing #bignames also receives split 353 replies <= 512B + single 366.
        latecomer = IrcClient("127.0.0.1", port)
        latecomer.register("lateusr56")
        latecomer.send_line("JOIN #bignames")
        join_raw = []
        deadline = time.monotonic() + 5.0
        while time.monotonic() < deadline:
            batch = latecomer.recv_raw_lines(1, timeout=0.3)
            if not batch:
                continue
            join_raw.extend(batch)
            if any(b" 366 " in r for r in batch):
                break

        join_353 = [r for r in join_raw if b" 353 " in r]
        join_366 = [r for r in join_raw if b" 366 " in r]
        assert len(join_353) >= 2, join_353
        assert len(join_366) == 1, join_366
        join_seen = []
        for raw in join_353:
            assert len(raw) <= 512 and raw.endswith(b"\r\n"), len(raw)
            join_seen.extend(raw[:-2].decode("utf-8", errors="strict").split(" :", 1)[1].split(" "))
        assert len(join_seen) == count + 1 and len(set(join_seen)) == count + 1
        assert "@usr000000" in join_seen and "lateusr56" in join_seen
    finally:
        alice.close()
        bob.close()
        if latecomer is not None:
            latecomer.close()
        for c in crowd:
            c.close()


def main():
    if not __debug__:
        raise RuntimeError("Run without Python -O: tests use assert")
    port = pick_free_port()
    proc = start_server(port)
    tests = [
        ("EOL compatibility (\\r\\n and nc \\n)", test_eol_compatibility),
        ("Partial recv (non-blocking) & multi-command", test_partial_recv_nonblocking_and_multi_command),
        ("Oversized >512B lines & NUL bytes", test_oversized_lines_and_nul_bytes),
        ("QUIT trailing block & Flush-then-Close", test_quit_trailing_block_and_flush_then_close),
        ("Kill client mid-command (42 eval)", test_kill_half_command_client),
        ("Slow client backpressure (^Z) & SIGPIPE", lambda port: test_slow_client_backpressure_and_sigpipe(port, proc.pid)),
        ("TCP RST & fd/nick/channel/invite reuse", lambda port: test_rst_and_fd_nick_channel_invite_reuse(port, proc.pid)),
        ("20 concurrent clients load", test_concurrent_multi_client_load),
        ("RFC 512B outbound UTF-8 cap & multi-line 353 NAMES", test_rfc512_outbound_and_multiline_names),
    ]

    failed = 0
    try:
        for name, fn in tests:
            try:
                fn(port)
                assert proc.poll() is None, "Server exited unexpectedly"
                print("[PASS] " + name)
            except Exception as exc:
                failed += 1
                print("[FAIL] %s: %s" % (name, exc))

        # 10) Graceful SIGINT shutdown check (must exit cleanly with code 0).
        proc.send_signal(signal.SIGINT)
        try:
            rc = proc.wait(timeout=10.0)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
            failed += 1
            print("[FAIL] Graceful SIGINT shutdown: timed out")
        else:
            if rc == 0:
                with open(VALGRIND_LOG, errors="replace") as log:
                    report = log.read()
                if (re.search(r"ERROR SUMMARY:\s*0 errors\b", report)
                        and re.search(r"in use at exit:\s*0 bytes in 0 blocks", report)
                        and re.search(r"FILE DESCRIPTORS:\s*3 open(?: \(3 std\))? at exit", report)):
                    print("[PASS] Graceful SIGINT shutdown (exit code 0, no heap or fd leaks)")
                else:
                    failed += 1
                    print("[FAIL] Valgrind: see " + VALGRIND_LOG)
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
