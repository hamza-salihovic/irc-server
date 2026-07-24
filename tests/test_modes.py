#!/usr/bin/env python3
"""Regression checks for MODE parsing against the running IRC server."""

import os
import socket
import sys
import time

HOST = "127.0.0.1"
PORT = 6667
PASSWORD = "pass"


class IRCClient(object):
    def __init__(self, nick):
        self.nick = nick
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.settimeout(2.0)
        self.sock.connect((HOST, PORT))
        self.buffer = b""

    def send(self, line):
        self.sock.sendall((line + "\r\n").encode("ascii"))

    def _read_line(self, timeout):
        deadline = time.monotonic() + timeout
        while b"\r\n" not in self.buffer:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise socket.timeout()
            self.sock.settimeout(remaining)
            chunk = self.sock.recv(4096)
            if not chunk:
                raise RuntimeError("server closed the connection")
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b"\r\n", 1)
        return line.decode("utf-8", "replace")

    def replies(self, first_timeout=1.5, idle_timeout=0.1):
        lines = []
        timeout = first_timeout
        while True:
            try:
                lines.append(self._read_line(timeout))
            except socket.timeout:
                return lines
            timeout = idle_timeout

    def register(self):
        self.send("PASS " + PASSWORD)
        self.send("NICK " + self.nick)
        self.send("USER " + self.nick + " 0 * :MODE test")
        replies = self.replies()
        require_numeric(replies, "001", self.nick)

    def close(self):
        try:
            self.send("QUIT :MODE test complete")
        except (socket.error, RuntimeError):
            pass
        self.sock.close()


def fields(line):
    return line[1:].split() if line.startswith(":") else line.split()


def numeric_lines(lines, number):
    return [fields(line) for line in lines if len(fields(line)) > 1 and fields(line)[1] == number]


def require(condition, message):
    if not condition:
        raise AssertionError(message)
    print("PASS " + message)


def require_numeric(lines, number, nick):
    matches = numeric_lines(lines, number)
    require(len(matches) == 1 and matches[0][2] == nick,
            "one %s reply addressed to %s" % (number, nick))
    return matches[0]


def mode_reply(lines, nick, channel):
    reply = require_numeric(lines, "324", nick)
    require(len(reply) >= 5 and reply[3] == channel and reply[4].startswith("+"),
            "324 has channel and mode fields")
    return reply


def run():
    suffix = str(os.getpid())
    channel = "#modes" + suffix
    owner_nick = "owner" + suffix
    outsider_nick = "outsider" + suffix
    key = "key" + suffix
    owner = None
    outsider = None
    try:
        owner = IRCClient(owner_nick)
        owner.register()
        owner.send("JOIN " + channel)
        owner.replies()

        owner.send("MODE " + channel + " +p secret")
        unknown = numeric_lines(owner.replies(), "472")
        require(len(unknown) == 1 and unknown[0][2:4] == [owner_nick, "p"],
                "+p secret returns exactly one 472 for p")

        owner.send("MODE " + channel + " +k " + key)
        owner.replies()
        owner.send("MODE " + channel)
        member_modes = mode_reply(owner.replies(), owner_nick, channel)
        require(member_modes[3:] == [channel, "+k", key],
                "member 324 contains the exact key field: %s" % member_modes[3:])

        outsider = IRCClient(outsider_nick)
        outsider.register()
        outsider.send("MODE " + channel)
        outsider_modes = mode_reply(outsider.replies(), outsider_nick, channel)
        require(outsider_modes[3:] == [channel, "+k"],
                "outsider 324 omits the key field")

        outsider.send("JOIN " + channel + " " + key)
        outsider.replies()
        owner.replies()

        owner.send("MODE " + channel + " +it")
        changed = owner.replies()
        require(any(fields(line)[1:4] == ["MODE", channel, "+it"] for line in changed),
                "+it broadcasts the exact mode fields")

        owner.send("MODE " + channel + " +o-o " + outsider_nick + " " + outsider_nick)
        changed = owner.replies()
        require(any(fields(line)[1:] == ["MODE", channel, "+o-o", outsider_nick, outsider_nick]
                    for line in changed),
                "+o-o consumes one parameter per o")

        outsider.send("MODE " + channel + " -i")
        denied = require_numeric(outsider.replies(), "482", outsider_nick)
        require(denied[3] == channel,
                "+o-o leaves the target without operator privileges")

        owner.send("MODE " + channel + " +k")
        missing = require_numeric(owner.replies(), "461", owner_nick)
        require(missing[3:] == ["MODE", ":Not", "enough", "parameters"],
                "+k without a key returns 461 MODE")
    finally:
        if outsider is not None:
            outsider.close()
        if owner is not None:
            owner.close()


def main():
    try:
        run()
    except (AssertionError, OSError, RuntimeError) as error:
        print("FAIL " + str(error))
        return 1
    print("PASS MODE regression suite")
    return 0


if __name__ == "__main__":
    sys.exit(main())
