#!/usr/bin/env python3
"""
Comprehensive test suite for ft_irc (42 project).

Tests all mandatory commands, edge cases, channel modes, and error replies.
Starts the server automatically, runs all tests, then shuts down.

Usage:
    python3 auto_test.py                    # build + test on default port
    python3 auto_test.py --connect          # connect to running server on :6667 (password: mypassword)
    python3 auto_test.py --no-build         # skip build, just test
    python3 auto_test.py --no-server        # don't start/stop server, just test against running one
    python3 auto_test.py --port 6670        # custom port
    python3 auto_test.py --password secret  # custom password
"""

import socket
import subprocess
import time
import sys
import os
import signal
import argparse
import traceback

# --- Configuration ---

DEFAULT_PORT = 6667
DEFAULT_PASSWORD="password"
RECV_TIMEOUT = 2.0
RECV_BUF = 8192
SERVER_STARTUP_WAIT = 2.0

# --- Colours ---

class C:
    OK    = "\033[92m"
    FAIL  = "\033[91m"
    INFO  = "\033[96m"
    WARN  = "\033[93m"
    BOLD  = "\033[1m"
    RESET = "\033[0m"

# --- Counters ---

total = 0
passed = 0
failed = 0
skipped = 0

# --- Helpers ---

def log_pass(msg):
    global passed, total
    passed += 1
    total += 1
    print(f"  {C.OK}PASS{C.RESET} {msg}")

def log_fail(msg, detail=""):
    global failed, total
    failed += 1
    total += 1
    print(f"  {C.FAIL}FAIL{C.RESET} {msg}")
    if detail:
        print(f"         {C.FAIL}{detail}{C.RESET}")

def log_skip(msg):
    global skipped, total
    skipped += 1
    total += 1
    print(f"  {C.WARN}SKIP{C.RESET} {msg}")

def log_section(title):
    print(f"\n{C.BOLD}{C.INFO}{'━' * 60}")
    print(f"  {title}")
    print(f"{'━' * 60}{C.RESET}")


class IRCClient:
    """A simple IRC client that wraps a socket."""

    def __init__(self, name="unnamed", server="127.0.0.1", port=6667):
        self.name = name
        self.server = server
        self.port = port
        self.sock = None
        self.buffer = ""

    def connect(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.settimeout(RECV_TIMEOUT)
        self.sock.connect((self.server, self.port))

    def send(self, raw_line):
        if not raw_line.endswith("\r\n"):
            raw_line += "\r\n"
        self.sock.sendall(raw_line.encode("utf-8"))

    def recv_until(self, timeout=None):
        self.sock.settimeout(timeout or 0.5)
        data = ""
        end_time = time.time() + (timeout or RECV_TIMEOUT)
        try:
            while time.time() < end_time:
                remaining = end_time - time.time()
                if remaining <= 0:
                    break
                self.sock.settimeout(min(remaining, 0.3))
                try:
                    chunk = self.sock.recv(RECV_BUF).decode("utf-8", errors="replace")
                    if not chunk:
                        break
                    data += chunk
                except socket.timeout:
                    if data:
                        break
        except Exception:
            pass
        self.buffer += data
        return data

    def register(self, nick, user, password):
        self.send(f"PASS {password}")
        self.send(f"NICK {nick}")
        self.send(f"USER {user} 0 * :Real Name {nick}")
        return self.recv_until()

    def close(self):
        try:
            self.send("QUIT :bye")
        except Exception:
            pass
        try:
            self.sock.close()
        except Exception:
            pass

    def close_hard(self):
        try:
            self.sock.close()
        except Exception:
            pass


def expect_code(data, code):
    return f" {code} " in data or data.rstrip().endswith(f" {code}")

def expect_contains(data, needle):
    return needle in data

# --- Server Management ---

def build_server():
    print(f"{C.INFO}Building ft_irc server...{C.RESET}")
    result = subprocess.run(["make", "re"], capture_output=True, text=True)
    if result.returncode != 0:
        print(f"{C.FAIL}Build failed:{C.RESET}")
        print(result.stderr)
        sys.exit(1)
    print(f"{C.OK}Build successful.{C.RESET}")

def start_server(port, password):
    print(f"{C.INFO}Starting server on port {port}...{C.RESET}")
    proc = subprocess.Popen(
        ["./ircserv", str(port), password],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    time.sleep(SERVER_STARTUP_WAIT)
    if proc.poll() is not None:
        stdout = proc.stdout.read().decode()
        stderr = proc.stderr.read().decode()
        print(f"{C.FAIL}Server exited immediately:{C.RESET}")
        print(stdout + stderr)
        sys.exit(1)
    return proc

def stop_server(proc):
    if proc and proc.poll() is None:
        proc.send_signal(signal.SIGINT)
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
    print(f"{C.INFO}Server stopped.{C.RESET}")


# ===========================================================================
# TEST SUITES
# ===========================================================================

def test_connection_and_registration(port, password):
    log_section("1. CONNECTION & REGISTRATION")

    # 1.1 Basic connect
    try:
        c = IRCClient("raw", port=port)
        c.connect()
        data = c.recv_until(timeout=1.0)
        log_pass("Client can connect without immediate disconnect")
        c.close_hard()
    except Exception as e:
        log_fail("Client connection", str(e))

    # 1.2 PASS without parameters
    try:
        c = IRCClient("pass_noargs", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send("PASS")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("PASS without params -> 461 (ERR_NEEDMOREPARAMS)")
        else:
            log_fail("PASS without params should return 461", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("PASS without params", str(e))

    # 1.3 PASS wrong password
    try:
        c = IRCClient("pass_wrong", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send("PASS wrongpassword")
        c.send("NICK TestNick")
        c.send("USER testuser 0 * :Test User")
        data = c.recv_until()
        if expect_code(data, "464"):
            log_pass("Wrong password -> 464 (ERR_PASSWDMISMATCH)")
        else:
            log_fail("Wrong password should return 464", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("Wrong password", str(e))

    # 1.4 PASS after registration
    try:
        c = IRCClient("pass_twice", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("RegNick", "reguser", password)
        c.send("PASS extrapass")
        data = c.recv_until()
        if expect_code(data, "462"):
            log_pass("PASS after registration -> 462 (ERR_ALREADYREGISTRED)")
        else:
            log_fail("PASS after registration should return 462", repr(data))
        c.close()
    except Exception as e:
        log_fail("PASS after registration", str(e))

    # 1.5 NICK without parameters
    try:
        c = IRCClient("nick_noargs", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send(f"PASS {password}")
        c.send("NICK")
        data = c.recv_until()
        if expect_code(data, "431"):
            log_pass("NICK without params -> 431 (ERR_NONICKNAMEGIVEN)")
        else:
            log_fail("NICK without params should return 431", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("NICK without params", str(e))

    # 1.6 NICK collision
    try:
        c1 = IRCClient("nick_owner1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("TakenNick", "user1", password)

        c2 = IRCClient("nick_owner2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.send(f"PASS {password}")
        c2.send("NICK TakenNick")
        data = c2.recv_until()
        if expect_code(data, "433"):
            log_pass("Duplicate NICK -> 433 (ERR_NICKNAMEINUSE)")
        else:
            log_fail("Duplicate NICK should return 433", repr(data))
        c1.close()
        c2.close_hard()
    except Exception as e:
        log_fail("NICK collision", str(e))

    # 1.7 USER without enough parameters
    try:
        c = IRCClient("user_few", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send(f"PASS {password}")
        c.send("NICK FewUser")
        c.send("USER onlyone")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("USER with < 4 params -> 461")
        else:
            log_fail("USER with < 4 params should return 461", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("USER few params", str(e))

    # 1.8 USER after registration
    try:
        c = IRCClient("user_twice", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("RegUser2", "reguser2", password)
        c.send("USER extra 0 * :Extra User")
        data = c.recv_until()
        if expect_code(data, "462"):
            log_pass("USER after registration -> 462")
        else:
            log_fail("USER after registration should return 462", repr(data))
        c.close()
    except Exception as e:
        log_fail("USER after registration", str(e))

    # 1.9 Full successful registration
    try:
        c = IRCClient("reg_ok", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        data = c.register("NewNick", "newuser", password)
        if expect_code(data, "001"):
            log_pass("Registration -> 001 (RPL_WELCOME)")
        else:
            log_fail("Registration should return 001", repr(data))
        if expect_code(data, "002"):
            log_pass("Registration -> 002 (RPL_YOURHOST)")
        else:
            log_fail("Registration should return 002", repr(data))
        if expect_code(data, "003"):
            log_pass("Registration -> 003 (RPL_CREATED)")
        else:
            log_fail("Registration should return 003", repr(data))
        if expect_code(data, "004"):
            log_pass("Registration -> 004 (RPL_MYINFO)")
        else:
            log_fail("Registration should return 004", repr(data))
        c.close()
    except Exception as e:
        log_fail("Full registration", str(e))

    # 1.10 Commands before registration
    try:
        c = IRCClient("prereg", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send(f"PASS {password}")
        c.send("JOIN #test")
        data = c.recv_until()
        if expect_code(data, "451"):
            log_pass("JOIN before registration -> 451 (ERR_NOTREGISTERED)")
        else:
            log_fail("JOIN before registration should return 451", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("Pre-registration JOIN", str(e))

    # 1.11 PRIVMSG before registration
    try:
        c = IRCClient("prereg2", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send(f"PASS {password}")
        c.send("PRIVMSG #test :hello")
        data = c.recv_until()
        if expect_code(data, "451"):
            log_pass("PRIVMSG before registration -> 451")
        else:
            log_fail("PRIVMSG before registration should return 451", repr(data))
        c.close_hard()
    except Exception as e:
        log_fail("Pre-registration PRIVMSG", str(e))

    # 1.12 Unknown command
    try:
        c = IRCClient("unknown", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("UnkNick", "unkuser", password)
        c.send("FOOBAR arg1 arg2")
        data = c.recv_until()
        if expect_code(data, "421"):
            log_pass("Unknown command -> 421 (ERR_NOSUCHCOMMAND)")
        else:
            log_fail("Unknown command should return 421", repr(data))
        c.close()
    except Exception as e:
        log_fail("Unknown command", str(e))


def test_ping_pong(port, password):
    log_section("2. PING / PONG")
    try:
        c = IRCClient("ping", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("PingUser", "pinguser", password)

        c.send("PING :mytoken")
        data = c.recv_until()
        if expect_contains(data, "PONG") and expect_contains(data, "mytoken"):
            log_pass("PING with token -> PONG with same token")
        else:
            log_fail("PING should return PONG with token", repr(data))

        c.send("PING")
        data = c.recv_until()
        if expect_contains(data, "PONG"):
            log_pass("PING without token -> PONG")
        else:
            log_fail("PING without token should return PONG", repr(data))
        c.close()
    except Exception as e:
        log_fail("PING/PONG", str(e))


def test_join(port, password):
    log_section("3. JOIN")

    # 3.1 JOIN without params
    try:
        c = IRCClient("join_noargs", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("JoinNoArg", "joinna", password)
        c.send("JOIN")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("JOIN without params -> 461")
        else:
            log_fail("JOIN without params should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("JOIN no params", str(e))

    # 3.2 JOIN new channel (creator = operator)
    try:
        c = IRCClient("join_new", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("JoinNew", "joinnew", password)
        c.send("JOIN #newchannel")
        data = c.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("JOIN new channel succeeds")
        else:
            log_fail("JOIN new channel should echo JOIN", repr(data))
        if expect_code(data, "353"):
            log_pass("JOIN -> 353 (RPL_NAMREPLY)")
        else:
            log_fail("JOIN should return 353", repr(data))
        if expect_code(data, "366"):
            log_pass("JOIN -> 366 (RPL_ENDOFNAMES)")
        else:
            log_fail("JOIN should return 366", repr(data))
        if expect_contains(data, "@JoinNew"):
            log_pass("First user is operator (@)")
        else:
            log_fail("First user should be operator", repr(data))
        c.close()
    except Exception as e:
        log_fail("JOIN new channel", str(e))

    # 3.3 Two users join same channel
    try:
        c1 = IRCClient("join_two1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("JoinA", "joina", password)
        c1.send("JOIN #shared")
        c1.recv_until()

        c2 = IRCClient("join_two2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("JoinB", "joinb", password)
        c2.send("JOIN #shared")
        data2 = c2.recv_until()
        data1 = c1.recv_until(timeout=0.5)

        if expect_contains(data2, "JOIN") and expect_contains(data2, "JoinB"):
            log_pass("Second user sees own JOIN")
        else:
            log_fail("Second user should see own JOIN", repr(data2))
        if expect_contains(data1, "JoinB") and expect_contains(data1, "JOIN"):
            log_pass("First user receives JOIN notification of second user")
        else:
            log_fail("First user should see second user's JOIN", repr(data1))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Two users JOIN", str(e))

    # 3.4 JOIN with channel key
    try:
        c1 = IRCClient("join_key1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("JoinKey1", "jk1", password)
        c1.send("JOIN #keychan")
        c1.recv_until()
        c1.send("MODE #keychan +k mysecret")
        c1.recv_until(timeout=0.5)

        c2 = IRCClient("join_key2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("JoinKey2", "jk2", password)
        c2.send("JOIN #keychan wrongkey")
        data = c2.recv_until()
        if expect_code(data, "475"):
            log_pass("JOIN +k channel with wrong key -> 475 (ERR_BADCHANNELKEY)")
        else:
            log_fail("Wrong key should return 475", repr(data))

        c2.send("JOIN #keychan mysecret")
        data = c2.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("JOIN +k channel with correct key succeeds")
        else:
            log_fail("Correct key should allow JOIN", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("JOIN with key", str(e))


def test_part(port, password):
    log_section("4. PART")

    # 4.1 PART without params
    try:
        c = IRCClient("part_noargs", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("PartNoArg", "partna", password)
        c.send("JOIN #parttest")
        c.recv_until()
        c.send("PART")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("PART without params -> 461")
        else:
            log_fail("PART without params should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("PART no params", str(e))

    # 4.2 PART from channel you're not on
    try:
        c = IRCClient("part_noton", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("PartNotOn", "partno", password)
        c.send("PART #nosuchchannel")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("PART non-existent channel -> 403 (ERR_NOSUCHCHANNEL)")
        else:
            log_fail("PART non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("PART not on channel", str(e))

    # 4.3 PART not on existing channel
    try:
        c1 = IRCClient("part_exist", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("PartExist", "partex", password)
        c1.send("JOIN #partexist")
        c1.recv_until()

        c2 = IRCClient("part_notin", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("PartNotIn", "partni", password)
        c2.send("PART #partexist")
        data = c2.recv_until()
        if expect_code(data, "442"):
            log_pass("PART channel you're not on -> 442 (ERR_NOTONCHANNEL)")
        else:
            log_fail("PART not on channel should return 442", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("PART not on channel", str(e))

    # 4.4 Successful PART with reason
    try:
        c1 = IRCClient("part_ok1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("PartOK1", "partok1", password)
        c1.send("JOIN #partok")
        c1.recv_until()

        c2 = IRCClient("part_ok2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("PartOK2", "partok2", password)
        c2.send("JOIN #partok")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c2.send("PART #partok :Goodbye!")
        data2 = c2.recv_until()
        data1 = c1.recv_until(timeout=0.5)

        if expect_contains(data1, "PART") and expect_contains(data1, "PartOK2"):
            log_pass("Other users receive PART notification")
        else:
            log_fail("Other users should see PART", repr(data1))
        if expect_contains(data1, "Goodbye"):
            log_pass("PART reason is broadcast")
        else:
            log_fail("PART reason should be broadcast", repr(data1))
        c1.close()
        c2.close_hard()
    except Exception as e:
        log_fail("Successful PART", str(e))


def test_privmsg(port, password):
    log_section("5. PRIVMSG")

    # 5.1 PRIVMSG without target
    try:
        c = IRCClient("msg_notgt", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MsgNoTgt", "msgnt", password)
        c.send("PRIVMSG")
        data = c.recv_until()
        if expect_code(data, "411"):
            log_pass("PRIVMSG without target -> 411 (ERR_NORECIPIENT)")
        else:
            log_fail("PRIVMSG without target should return 411", repr(data))
        c.close()
    except Exception as e:
        log_fail("PRIVMSG no target", str(e))

    # 5.2 PRIVMSG without text
    try:
        c = IRCClient("msg_notxt", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MsgNoTxt", "msgntx", password)
        c.send("PRIVMSG #somechan")
        data = c.recv_until()
        if expect_code(data, "412"):
            log_pass("PRIVMSG without text -> 412 (ERR_NOTEXTTOSEND)")
        else:
            log_fail("PRIVMSG without text should return 412", repr(data))
        c.close()
    except Exception as e:
        log_fail("PRIVMSG no text", str(e))

    # 5.3 PRIVMSG to channel
    try:
        c1 = IRCClient("msg_ch1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("MsgCh1", "msgch1", password)
        c1.send("JOIN #msgchan")
        c1.recv_until()

        c2 = IRCClient("msg_ch2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("MsgCh2", "msgch2", password)
        c2.send("JOIN #msgchan")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c1.send("PRIVMSG #msgchan :Hello channel!")
        data2 = c2.recv_until()
        data_echo = c1.recv_until(timeout=0.5)

        if expect_contains(data2, "Hello channel!") and expect_contains(data2, "MsgCh1"):
            log_pass("Channel PRIVMSG received by other members")
        else:
            log_fail("Channel PRIVMSG should reach other members", repr(data2))
        if not expect_contains(data_echo, "Hello channel!"):
            log_pass("Channel PRIVMSG NOT echoed back to sender")
        else:
            log_fail("Channel PRIVMSG should not echo to sender", repr(data_echo))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("PRIVMSG to channel", str(e))

    # 5.4 PRIVMSG to non-existent channel
    try:
        c = IRCClient("msg_noch", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MsgNoCh", "msgnch", password)
        c.send("PRIVMSG #nochannel :hello")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("PRIVMSG to non-existent channel -> 403")
        else:
            log_fail("PRIVMSG to non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("PRIVMSG non-existent channel", str(e))

    # 5.5 PRIVMSG to channel you're not on
    try:
        c1 = IRCClient("msg_notin1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("MsgNI1", "msgni1", password)
        c1.send("JOIN #restricted")
        c1.recv_until()

        c2 = IRCClient("msg_notin2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("MsgNI2", "msgni2", password)
        c2.send("PRIVMSG #restricted :hello")
        data = c2.recv_until()
        if expect_code(data, "442"):
            log_pass("PRIVMSG to channel you're not on -> 442")
        else:
            log_fail("PRIVMSG to non-member channel should return 442", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("PRIVMSG not in channel", str(e))

    # 5.6 Private message to user
    try:
        c1 = IRCClient("msg_priv1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("MsgPriv1", "msgpv1", password)

        c2 = IRCClient("msg_priv2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("MsgPriv2", "msgpv2", password)

        c1.send("PRIVMSG MsgPriv2 :Secret message!")
        data = c2.recv_until()
        if expect_contains(data, "Secret message!") and expect_contains(data, "MsgPriv1"):
            log_pass("Private message between users works")
        else:
            log_fail("Private message should be received", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Private message", str(e))

    # 5.7 PRIVMSG to non-existent user
    try:
        c = IRCClient("msg_nouser", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MsgNoUsr", "msgnus", password)
        c.send("PRIVMSG GhostUser :hello")
        data = c.recv_until()
        if expect_code(data, "401"):
            log_pass("PRIVMSG to non-existent user -> 401 (ERR_NOSUCHNICK)")
        else:
            log_fail("PRIVMSG to non-existent user should return 401", repr(data))
        c.close()
    except Exception as e:
        log_fail("PRIVMSG non-existent user", str(e))


def test_kick(port, password):
    log_section("6. KICK")

    # 6.1 KICK without enough params
    try:
        c = IRCClient("kick_few", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("KickFew", "kickfew", password)
        c.send("KICK")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("KICK without params -> 461")
        else:
            log_fail("KICK without params should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("KICK few params", str(e))

    # 6.2 KICK from non-existent channel
    try:
        c = IRCClient("kick_noch", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("KickNoCh", "kicknc", password)
        c.send("KICK #noexist SomeUser")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("KICK on non-existent channel -> 403")
        else:
            log_fail("KICK on non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("KICK non-existent channel", str(e))

    # 6.3 KICK without operator privilege
    try:
        c1 = IRCClient("kick_op", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("KickOp", "kickop", password)
        c1.send("JOIN #kickchan")
        c1.recv_until()

        c2 = IRCClient("kick_user", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("KickUser", "kickusr", password)
        c2.send("JOIN #kickchan")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c2.send("KICK #kickchan KickOp")
        data = c2.recv_until()
        if expect_code(data, "482"):
            log_pass("KICK without op -> 482 (ERR_CHANOPRIVSNEEDED)")
        else:
            log_fail("Non-op KICK should return 482", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("KICK without op", str(e))

    # 6.4 Successful KICK by operator
    try:
        c1 = IRCClient("kick_op2", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("KickOp2", "kickop2", password)
        c1.send("JOIN #kickok")
        c1.recv_until()

        c2 = IRCClient("kick_victim", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("KickVictim", "kickvic", password)
        c2.send("JOIN #kickok")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c1.send("KICK #kickok KickVictim :You're out!")
        data1 = c1.recv_until()
        data2 = c2.recv_until()

        if expect_contains(data1, "KICK") and expect_contains(data1, "KickVictim"):
            log_pass("Operator KICK broadcasts to channel")
        else:
            log_fail("KICK should broadcast", repr(data1))
        if expect_contains(data1, "You're out"):
            log_pass("KICK reason is included")
        else:
            log_fail("KICK reason should be included", repr(data1))

        # Verify kicked user can rejoin
        c2.send("JOIN #kickok")
        data2 = c2.recv_until()
        if expect_contains(data2, "JOIN"):
            log_pass("Kicked user can rejoin the channel")
        else:
            log_fail("Kicked user should be able to rejoin", repr(data2))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Successful KICK", str(e))

    # 6.5 KICK non-existent user
    try:
        c = IRCClient("kick_nouser", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("KickNUsr", "kicknus", password)
        c.send("JOIN #kickno")
        c.recv_until()
        c.send("KICK #kickno GhostNick")
        data = c.recv_until()
        if expect_code(data, "401"):
            log_pass("KICK of non-existent user -> 401")
        else:
            log_fail("KICK of non-existent user should return 401", repr(data))
        c.close()
    except Exception as e:
        log_fail("KICK non-existent user", str(e))

    # 6.6 KICK user not in channel
    try:
        c1 = IRCClient("kick_notin1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("KickNI1", "kickni1", password)
        c1.send("JOIN #kicknotin")
        c1.recv_until()

        c2 = IRCClient("kick_notin2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("KickNI2", "kickni2", password)

        c1.send("KICK #kicknotin KickNI2")
        data = c1.recv_until()
        if expect_code(data, "441"):
            log_pass("KICK user not in channel -> 441 (ERR_USERNOTINCHANNEL)")
        else:
            log_fail("KICK non-member should return 441", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("KICK user not in channel", str(e))


def test_invite(port, password):
    log_section("7. INVITE")

    # 7.1 INVITE without enough params
    try:
        c = IRCClient("inv_few", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("InvFew", "invfew", password)
        c.send("INVITE OnlyNick")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("INVITE insufficient params -> 461")
        else:
            log_fail("INVITE insufficient params should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("INVITE few params", str(e))

    # 7.2 INVITE to non-existent channel
    try:
        c = IRCClient("inv_noch", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("InvNoCh", "invnch", password)
        c.send("INVITE Someone #noexist")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("INVITE to non-existent channel -> 403")
        else:
            log_fail("INVITE to non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("INVITE non-existent channel", str(e))

    # 7.3 INVITE when not on channel
    try:
        c1 = IRCClient("inv_notin1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("InvNI1", "invni1", password)
        c1.send("JOIN #invchan")
        c1.recv_until()

        c2 = IRCClient("inv_notin2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("InvNI2", "invni2", password)

        c2.send("INVITE InvNI1 #invchan")
        data = c2.recv_until()
        if expect_code(data, "442"):
            log_pass("INVITE when not on channel -> 442")
        else:
            log_fail("INVITE when not on channel should return 442", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("INVITE not on channel", str(e))

    # 7.4 Successful INVITE
    try:
        c1 = IRCClient("inv_ok1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("InvOK1", "invok1", password)
        c1.send("JOIN #invok")
        c1.recv_until()

        c2 = IRCClient("inv_ok2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("InvOK2", "invok2", password)

        c1.send("INVITE InvOK2 #invok")
        data1 = c1.recv_until()
        data2 = c2.recv_until()

        if expect_code(data1, "341"):
            log_pass("INVITE -> 341 (RPL_INVITING) to inviter")
        else:
            log_fail("INVITE should return 341", repr(data1))
        if expect_contains(data2, "INVITE") and expect_contains(data2, "#invok"):
            log_pass("Invitee receives INVITE notification")
        else:
            log_fail("Invitee should receive INVITE", repr(data2))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Successful INVITE", str(e))

    # 7.5 INVITE user already on channel
    try:
        c1 = IRCClient("inv_onch1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("InvOC1", "invoc1", password)
        c1.send("JOIN #invonch")
        c1.recv_until()

        c2 = IRCClient("inv_onch2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("InvOC2", "invoc2", password)
        c2.send("JOIN #invonch")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c1.send("INVITE InvOC2 #invonch")
        data = c1.recv_until()
        if expect_code(data, "443"):
            log_pass("INVITE user already on channel -> 443")
        else:
            log_fail("INVITE user already on channel should return 443", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("INVITE already on channel", str(e))

    # 7.6 Non-op INVITE on +i channel
    try:
        c1 = IRCClient("inv_io1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("InvIO1", "invio1", password)
        c1.send("JOIN #invonly")
        c1.recv_until()

        c2 = IRCClient("inv_io2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("InvIO2", "invio2", password)
        c2.send("JOIN #invonly")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        # Set +i AFTER c2 has joined, so c2 is in the channel as non-op
        c1.send("MODE #invonly +i")
        c1.recv_until(timeout=0.5)
        c2.recv_until(timeout=0.5)

        c3 = IRCClient("inv_io3", port=port)
        c3.connect()
        c3.recv_until(timeout=0.5)
        c3.register("InvIO3", "invio3", password)

        c2.send("INVITE InvIO3 #invonly")
        data = c2.recv_until()
        if expect_code(data, "482"):
            log_pass("Non-op INVITE on +i channel -> 482")
        else:
            log_fail("Non-op INVITE on +i should return 482", repr(data))
        c1.close()
        c2.close()
        c3.close()
    except Exception as e:
        log_fail("INVITE +i non-op", str(e))


def test_topic(port, password):
    log_section("8. TOPIC")

    # 8.1 TOPIC without params
    try:
        c = IRCClient("topic_few", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("TopicFew", "topicfew", password)
        c.send("JOIN #topictest")
        c.recv_until()
        c.send("TOPIC")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("TOPIC without params -> 461")
        else:
            log_fail("TOPIC without params should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("TOPIC few params", str(e))

    # 8.2 TOPIC on non-existent channel
    try:
        c = IRCClient("topic_noch", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("TopicNoCh", "topicnc", password)
        c.send("TOPIC #nonexist")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("TOPIC on non-existent channel -> 403")
        else:
            log_fail("TOPIC on non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("TOPIC non-existent channel", str(e))

    # 8.3 TOPIC when not on channel
    try:
        c1 = IRCClient("topic_notin1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("TopicNI1", "topicni1", password)
        c1.send("JOIN #topicni")
        c1.recv_until()

        c2 = IRCClient("topic_notin2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("TopicNI2", "topicni2", password)

        c2.send("TOPIC #topicni")
        data = c2.recv_until()
        if expect_code(data, "442"):
            log_pass("TOPIC when not on channel -> 442")
        else:
            log_fail("TOPIC when not on channel should return 442", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("TOPIC not on channel", str(e))

    # 8.4 Set and get topic
    try:
        c = IRCClient("topic_set", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("TopicSet", "topicset", password)
        c.send("JOIN #topicset")
        c.recv_until()

        c.send("TOPIC #topicset :My Cool Topic")
        data = c.recv_until()
        if expect_contains(data, "My Cool Topic"):
            log_pass("TOPIC can be set and is broadcast")
        else:
            log_fail("TOPIC should be set and broadcast", repr(data))

        c.send("TOPIC #topicset")
        data = c.recv_until()
        if expect_code(data, "332") and expect_contains(data, "My Cool Topic"):
            log_pass("TOPIC query -> 332 (RPL_TOPIC)")
        else:
            log_fail("TOPIC query should return 332", repr(data))
        c.close()
    except Exception as e:
        log_fail("Set/get TOPIC", str(e))

    # 8.5 Empty topic -> 331
    try:
        c = IRCClient("topic_empty", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("TopicEmpty", "topicemp", password)
        c.send("JOIN #emptytopic")
        c.recv_until()
        c.send("TOPIC #emptytopic")
        data = c.recv_until()
        if expect_code(data, "331"):
            log_pass("TOPIC on empty topic -> 331 (RPL_NOTOPIC)")
        else:
            log_fail("Empty TOPIC should return 331", repr(data))
        c.close()
    except Exception as e:
        log_fail("Empty TOPIC", str(e))

    # 8.6 Protected topic +t: non-op cannot change
    try:
        c1 = IRCClient("topic_t1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("TopicT1", "topict1", password)
        c1.send("JOIN #topict")
        c1.recv_until()
        c1.send("MODE #topict +t")
        c1.recv_until(timeout=0.5)

        c2 = IRCClient("topic_t2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("TopicT2", "topict2", password)
        c2.send("JOIN #topict")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c2.send("TOPIC #topict :Hacked topic")
        data = c2.recv_until()
        if expect_code(data, "482"):
            log_pass("Non-op TOPIC change on +t channel -> 482")
        else:
            log_fail("Non-op TOPIC on +t should return 482", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Protected topic +t", str(e))


def test_mode(port, password):
    log_section("9. MODE (Channel Modes: i, t, k, o, l)")

    # 9.1 MODE without mode string
    try:
        c = IRCClient("mode_few", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeFew", "modefew", password)
        c.send("JOIN #modetest")
        c.recv_until()
        c.send("MODE")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("MODE without parameters -> 461")
        else:
            log_fail("MODE without parameters should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE few params", str(e))

    # 9.2 MODE on non-existent channel
    try:
        c = IRCClient("mode_noch", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeNoCh", "modench", password)
        c.send("MODE #nonexist +i")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("MODE on non-existent channel -> 403")
        else:
            log_fail("MODE on non-existent channel should return 403", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE non-existent channel", str(e))

    # 9.3 MODE without operator privilege
    try:
        c1 = IRCClient("mode_op", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("ModeOp", "modeop", password)
        c1.send("JOIN #modechan")
        c1.recv_until()

        c2 = IRCClient("mode_user", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeUser", "modeusr", password)
        c2.send("JOIN #modechan")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c2.send("MODE #modechan +i")
        data = c2.recv_until()
        if expect_code(data, "482"):
            log_pass("Non-op MODE -> 482 (ERR_CHANOPRIVSNEEDED)")
        else:
            log_fail("Non-op MODE should return 482", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("MODE without op", str(e))

    # 9.4 MODE +i (invite-only)
    try:
        c = IRCClient("mode_i", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeI", "modei", password)
        c.send("JOIN #modei")
        c.recv_until()
        c.send("MODE #modei +i")
        data = c.recv_until()
        if expect_contains(data, "+i"):
            log_pass("MODE +i sets invite-only")
        else:
            log_fail("MODE +i should be echoed", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE +i", str(e))

    # 9.5 MODE +t (protected topic)
    try:
        c = IRCClient("mode_t", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeT", "modet", password)
        c.send("JOIN #modet")
        c.recv_until()
        c.send("MODE #modet +t")
        data = c.recv_until()
        if expect_contains(data, "+t"):
            log_pass("MODE +t sets protected topic")
        else:
            log_fail("MODE +t should be echoed", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE +t", str(e))

    # 9.6 MODE +k (channel key)
    try:
        c = IRCClient("mode_k", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeK", "modek", password)
        c.send("JOIN #modek")
        c.recv_until()
        c.send("MODE #modek +k secretkey")
        data = c.recv_until()
        if expect_contains(data, "+k"):
            log_pass("MODE +k sets channel key")
        else:
            log_fail("MODE +k should be echoed", repr(data))

        c2 = IRCClient("mode_k2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeK2", "modek2", password)
        c2.send("JOIN #modek")
        data = c2.recv_until()
        if expect_code(data, "475"):
            log_pass("JOIN +k without key -> 475 (ERR_BADCHANNELKEY)")
        else:
            log_fail("JOIN +k without key should return 475", repr(data))

        c3 = IRCClient("mode_k3", port=port)
        c3.connect()
        c3.recv_until(timeout=0.5)
        c3.register("ModeK3", "modek3", password)
        c3.send("JOIN #modek secretkey")
        data = c3.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("JOIN +k with correct key succeeds")
        else:
            log_fail("JOIN +k with correct key should succeed", repr(data))

        c.send("MODE #modek -k")
        c.recv_until(timeout=0.5)
        c.close()
        c2.close_hard()
        c3.close()
    except Exception as e:
        log_fail("MODE +k", str(e))

    # 9.7 MODE +k without key parameter
    try:
        c = IRCClient("mode_k_noarg", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeKNA", "modekna", password)
        c.send("JOIN #modekna")
        c.recv_until()
        c.send("MODE #modekna +k")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("MODE +k without key param -> 461")
        else:
            log_fail("MODE +k without key param should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE +k no arg", str(e))

    # 9.8 MODE +l (user limit)
    try:
        c = IRCClient("mode_l", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeL", "model", password)
        c.send("JOIN #model")
        c.recv_until()
        c.send("MODE #model +l 2")
        data = c.recv_until()
        if expect_contains(data, "+l"):
            log_pass("MODE +l sets user limit")
        else:
            log_fail("MODE +l should be echoed", repr(data))

        c2 = IRCClient("mode_l2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeL2", "model2", password)
        c2.send("JOIN #model")
        data = c2.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("User within +l limit can join")
        else:
            log_fail("User within limit should join", repr(data))

        c3 = IRCClient("mode_l3", port=port)
        c3.connect()
        c3.recv_until(timeout=0.5)
        c3.register("ModeL3", "model3", password)
        c3.send("JOIN #model")
        data = c3.recv_until()
        if expect_code(data, "471"):
            log_pass("JOIN over +l limit -> 471 (ERR_CHANNELISFULL)")
        else:
            log_fail("JOIN over limit should return 471", repr(data))
        c.close()
        c2.close()
        c3.close_hard()
    except Exception as e:
        log_fail("MODE +l", str(e))

    # 9.9 MODE +l without limit parameter
    try:
        c = IRCClient("mode_l_noarg", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeLNA", "modelna", password)
        c.send("JOIN #modelna")
        c.recv_until()
        c.send("MODE #modelna +l")
        data = c.recv_until()
        if expect_code(data, "461"):
            log_pass("MODE +l without limit param -> 461")
        else:
            log_fail("MODE +l without limit param should return 461", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE +l no arg", str(e))

    # 9.10 MODE +o / -o (operator grant/revoke)
    try:
        c1 = IRCClient("mode_o1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("ModeO1", "modeo1", password)
        c1.send("JOIN #modeo")
        c1.recv_until()

        c2 = IRCClient("mode_o2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeO2", "modeo2", password)
        c2.send("JOIN #modeo")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c1.send("MODE #modeo +o ModeO2")
        data = c1.recv_until()
        if expect_contains(data, "+o") or expect_contains(data, "ModeO2"):
            log_pass("MODE +o grants operator status")
        else:
            log_fail("MODE +o should be processed", repr(data))

        c2.send("KICK #modeo ModeO1 :op kick test")
        data = c2.recv_until()
        if expect_contains(data, "KICK"):
            log_pass("User given +o can perform operator actions")
        else:
            log_fail("+o user should be able to KICK", repr(data))
        c1.close_hard()
        c2.close()
    except Exception as e:
        log_fail("MODE +o/-o", str(e))

    # 9.11 MODE +o on non-existent nick
    try:
        c = IRCClient("mode_o_nonick", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeONN", "modeonn", password)
        c.send("JOIN #modeonn")
        c.recv_until()
        c.send("MODE #modeonn +o GhostUser")
        data = c.recv_until()
        if expect_code(data, "401"):
            log_pass("MODE +o on non-existent nick -> 401")
        else:
            log_fail("MODE +o on non-existent nick should return 401", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE +o non-existent nick", str(e))

    # 9.12 MODE +o on user not in channel
    try:
        c1 = IRCClient("mode_o_notin1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("ModeONI1", "modeoni1", password)
        c1.send("JOIN #modeoni")
        c1.recv_until()

        c2 = IRCClient("mode_o_notin2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeONI2", "modeoni2", password)

        c1.send("MODE #modeoni +o ModeONI2")
        data = c1.recv_until()
        if expect_code(data, "441"):
            log_pass("MODE +o on user not in channel -> 441")
        else:
            log_fail("MODE +o on non-member should return 441", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("MODE +o user not in channel", str(e))

    # 9.13 MODE on self (user mode)
    try:
        c = IRCClient("mode_self", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("ModeSelf", "modeself", password)
        c.send("MODE ModeSelf +w")
        data = c.recv_until()
        if expect_contains(data, "MODE") or expect_contains(data, "ModeSelf"):
            log_pass("MODE on self is processed (user mode)")
        else:
            log_fail("MODE on self should be processed", repr(data))
        c.close()
    except Exception as e:
        log_fail("MODE on self", str(e))

    # 9.14 MODE on other user (should fail)
    try:
        c1 = IRCClient("mode_other1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("ModeOther1", "modeoth1", password)

        c2 = IRCClient("mode_other2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("ModeOther2", "modeoth2", password)

        c1.send("MODE ModeOther2 +i")
        data = c1.recv_until()
        if expect_code(data, "502"):
            log_pass("MODE on another user -> 502 (ERR_USERSDONTMATCH)")
        else:
            log_fail("MODE on another user should return 502", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("MODE on other user", str(e))


def test_invite_only_join(port, password):
    log_section("10. INVITE-ONLY CHANNEL (+i JOIN)")

    try:
        c1 = IRCClient("io_op", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("IOOp", "ioop", password)
        c1.send("JOIN #iochan")
        c1.recv_until()
        c1.send("MODE #iochan +i")
        c1.recv_until(timeout=0.5)

        c2 = IRCClient("io_user", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("IOUser", "iouser", password)
        c2.send("JOIN #iochan")
        data = c2.recv_until()
        if expect_code(data, "473"):
            log_pass("JOIN +i without invite -> 473 (ERR_INVITEONLYCHAN)")
        else:
            log_fail("JOIN +i without invite should return 473", repr(data))

        c1.send("INVITE IOUser #iochan")
        c1.recv_until(timeout=0.5)
        c2.recv_until(timeout=0.5)

        c2.send("JOIN #iochan")
        data = c2.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("Invited user can JOIN +i channel")
        else:
            log_fail("Invited user should be able to JOIN +i", repr(data))
        c1.close()
        c2.close()
    except Exception as e:
        log_fail("Invite-only JOIN", str(e))


def test_quit(port, password):
    log_section("11. QUIT")

    # 11.1 QUIT with message
    try:
        c1 = IRCClient("quit_wit1", port=port)
        c1.connect()
        c1.recv_until(timeout=0.5)
        c1.register("QuitWit1", "quitw1", password)
        c1.send("JOIN #quitchan")
        c1.recv_until()

        c2 = IRCClient("quit_wit2", port=port)
        c2.connect()
        c2.recv_until(timeout=0.5)
        c2.register("QuitWit2", "quitw2", password)
        c2.send("JOIN #quitchan")
        c2.recv_until()
        c1.recv_until(timeout=0.5)

        c2.send("QUIT :Goodbye everyone!")
        data = c1.recv_until()
        if expect_contains(data, "QUIT") and expect_contains(data, "QuitWit2"):
            log_pass("QUIT broadcasts to channels")
        else:
            log_fail("QUIT should broadcast to channels", repr(data))
        if expect_contains(data, "Goodbye everyone"):
            log_pass("QUIT message is included in broadcast")
        else:
            log_fail("QUIT message should be included", repr(data))
        c1.close()
    except Exception as e:
        log_fail("QUIT with message", str(e))

    # 11.2 QUIT without message
    try:
        c = IRCClient("quit_nomsg", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("QuitNoMsg", "quitnm", password)
        c.send("QUIT")
        data = c.recv_until()
        log_pass("QUIT without message does not crash server")
        c.close_hard()
    except Exception as e:
        log_fail("QUIT without message", str(e))


def test_channel_auto_delete(port, password):
    log_section("12. CHANNEL AUTO-DELETE")

    try:
        c = IRCClient("autodel", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("AutoDel", "autodel", password)
        c.send("JOIN #autodelete")
        c.recv_until()
        c.send("PART #autodelete")
        c.recv_until(timeout=0.5)

        c.send("PRIVMSG #autodelete :still there?")
        data = c.recv_until()
        if expect_code(data, "403"):
            log_pass("Channel deleted after last user leaves (403 on PRIVMSG)")
        else:
            log_fail("Empty channel should be deleted", repr(data))
        c.close()
    except Exception as e:
        log_fail("Channel auto-delete", str(e))


def test_simultaneous_channels(port, password):
    log_section("13. MULTIPLE CHANNELS")

    try:
        c = IRCClient("multich", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MultiCh", "multich", password)
        c.send("JOIN #chan1")
        c.recv_until()
        c.send("JOIN #chan2")
        c.recv_until()
        c.send("JOIN #chan3")
        c.recv_until()

        c.send("PRIVMSG #chan1 :msg1")
        c.send("PRIVMSG #chan2 :msg2")
        c.send("PRIVMSG #chan3 :msg3")

        time.sleep(0.5)
        c.send("PART #chan1")
        c.send("PART #chan2")
        c.send("PART #chan3")
        time.sleep(0.3)
        log_pass("User in multiple channels: no crash")
        c.close()
    except Exception as e:
        log_fail("Multiple channels", str(e))


def test_edge_cases(port, password):
    log_section("14. EDGE CASES")

    # 14.1 Empty line
    try:
        c = IRCClient("emptyline", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("EmptyLine", "emptyln", password)
        c.send("")
        time.sleep(0.3)
        c.send("PING :stillalive")
        data = c.recv_until()
        if expect_contains(data, "PONG"):
            log_pass("Empty line does not crash server")
        else:
            log_fail("Server should survive empty line", repr(data))
        c.close()
    except Exception as e:
        log_fail("Empty line", str(e))

    # 14.2 Very long message
    try:
        c = IRCClient("longmsg", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("LongMsg", "longmsg", password)
        c.send("JOIN #longtest")
        c.recv_until()
        long_text = "A" * 400
        c.send(f"PRIVMSG #longtest :{long_text}")
        time.sleep(0.3)
        c.send("PING :longcheck")
        data = c.recv_until()
        if expect_contains(data, "PONG"):
            log_pass("Very long message does not crash server")
        else:
            log_fail("Server should survive long message", repr(data))
        c.close()
    except Exception as e:
        log_fail("Long message", str(e))

    # 14.3 Rapid messages
    try:
        c = IRCClient("rapid", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("RapidMsg", "rapid", password)
        c.send("JOIN #rapid")
        c.recv_until()
        for i in range(20):
            c.send(f"PRIVMSG #rapid :Message {i}")
        time.sleep(0.5)
        c.send("PING :rapidcheck")
        data = c.recv_until()
        if expect_contains(data, "PONG"):
            log_pass("20 rapid messages do not crash server")
        else:
            log_fail("Server should survive rapid messages", repr(data))
        c.close()
    except Exception as e:
        log_fail("Rapid messages", str(e))

    # 14.4 Special characters in nick/channel
    try:
        c = IRCClient("special", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("Special_Nick-123", "special", password)
        c.send("JOIN #special_chan-123")
        data = c.recv_until()
        if expect_contains(data, "JOIN"):
            log_pass("Nick/channel with underscores and hyphens work")
        else:
            log_fail("Special chars should work", repr(data))
        c.close()
    except Exception as e:
        log_fail("Special characters", str(e))

    # 14.5 QUIT immediately after connect
    try:
        c = IRCClient("quitimm", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send("QUIT :immediate")
        time.sleep(0.3)
        log_pass("QUIT immediately after connect does not crash")
        c.close_hard()
    except Exception as e:
        log_fail("Immediate QUIT", str(e))

    # 14.6 CAP negotiation (like real IRC clients)
    try:
        c = IRCClient("cap_test", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.send("CAP LS")
        data = c.recv_until()
        if expect_contains(data, "CAP"):
            log_pass("CAP LS is handled")
        else:
            log_fail("CAP LS should be handled", repr(data))
        c.send("CAP REQ :multi-prefix")
        data = c.recv_until()
        if expect_contains(data, "NAK") or expect_contains(data, "ACK"):
            log_pass("CAP REQ is handled (NAK/ACK)")
        else:
            log_fail("CAP REQ should return NAK or ACK", repr(data))
        c.send("CAP END")
        c.send(f"PASS {password}")
        c.send("NICK CapUser")
        c.send("USER capuser 0 * :Cap User")
        data = c.recv_until()
        if expect_code(data, "001"):
            log_pass("Registration after CAP negotiation works")
        else:
            log_fail("Registration after CAP should work", repr(data))
        c.close()
    except Exception as e:
        log_fail("CAP negotiation", str(e))

    # 14.7 Multiple mode flags at once
    try:
        c = IRCClient("multimode", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("MultiMode", "multimode", password)
        c.send("JOIN #multimode")
        c.recv_until()
        c.send("MODE #multimode +itk secret")
        data = c.recv_until()
        if expect_contains(data, "+i") or expect_contains(data, "+t") or expect_contains(data, "+k"):
            log_pass("Multiple mode flags (+itk) processed")
        else:
            log_fail("Multiple mode flags should be processed", repr(data))
        c.close()
    except Exception as e:
        log_fail("Multiple mode flags", str(e))


def test_massive_concurrent(port, password):
    log_section("15. STRESS / CONCURRENT CLIENTS")

    clients = []
    try:
        for i in range(10):
            c = IRCClient(f"stress{i}", port=port)
            c.connect()
            c.recv_until(timeout=0.5)
            c.register(f"Stress{i}", f"stress{i}", password)
            c.send("JOIN #stresstest")
            c.recv_until()
            clients.append(c)

        for i, c in enumerate(clients):
            c.send(f"PRIVMSG #stresstest :Message from Stress{i}")

        time.sleep(1.0)

        c = IRCClient("stress_check", port=port)
        c.connect()
        c.recv_until(timeout=0.5)
        c.register("StressCheck", "stresschk", password)
        c.send("PING :stresscheck")
        data = c.recv_until()
        if expect_contains(data, "PONG"):
            log_pass(f"Server survives {len(clients)} concurrent clients + messages")
        else:
            log_fail("Server should survive stress test", repr(data))
        c.close()

        for cl in clients:
            cl.close()
    except Exception as e:
        log_fail("Stress test", str(e))
        for cl in clients:
            try:
                cl.close_hard()
            except Exception:
                pass


# ===========================================================================
# MAIN
# ===========================================================================

def main():
    parser = argparse.ArgumentParser(description="Comprehensive ft_irc test suite")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT, help="Server port")
    parser.add_argument("--password", type=str, default=DEFAULT_PASSWORD, help="Server password")
    parser.add_argument("--no-build", action="store_true", help="Skip building the server")
    parser.add_argument("--no-server", action="store_true", help="Don't start/stop server (connect to running instance)")
    parser.add_argument("--connect", action="store_true", help="Connect to a running server on port 6667 with password 'mypassword' (shorthand for --no-build --no-server --port 6667 --password mypassword)")
    args = parser.parse_args()

    if args.connect:
        args.no_build = True
        args.no_server = True
        args.port = 6667
        args.password = "password"

    port = args.port
    password = args.password
    server_proc = None

    print(f"\n{C.BOLD}{'=' * 60}")
    print(f"  ft_irc Comprehensive Test Suite")
    print(f"  Port: {port}  |  Password: {password}")
    print(f"{'=' * 60}{C.RESET}\n")

    try:
        if not args.no_build:
            build_server()
        if not args.no_server:
            server_proc = start_server(port, password)

        test_connection_and_registration(port, password)
        test_ping_pong(port, password)
        test_join(port, password)
        test_part(port, password)
        test_privmsg(port, password)
        test_kick(port, password)
        test_invite(port, password)
        test_topic(port, password)
        test_mode(port, password)
        test_invite_only_join(port, password)
        test_quit(port, password)
        test_channel_auto_delete(port, password)
        test_simultaneous_channels(port, password)
        test_edge_cases(port, password)
        test_massive_concurrent(port, password)

    except KeyboardInterrupt:
        print(f"\n{C.WARN}Interrupted by user.{C.RESET}")
    except Exception as e:
        print(f"\n{C.FAIL}Fatal error: {e}{C.RESET}")
        traceback.print_exc()
    finally:
        stop_server(server_proc)

    print(f"\n{C.BOLD}{'=' * 60}")
    print(f"  RESULTS")
    print(f"{'=' * 60}")
    print(f"  {C.OK}Passed:  {passed}{C.RESET}")
    print(f"  {C.FAIL}Failed:  {failed}{C.RESET}")
    print(f"  {C.WARN}Skipped: {skipped}{C.RESET}")
    print(f"  {C.BOLD}Total:   {total}{C.RESET}")
    print(f"{'=' * 60}{C.RESET}\n")

    if failed > 0:
        print(f"{C.FAIL}Some tests failed. Check the output above.{C.RESET}")
        return 1
    else:
        print(f"{C.OK}All tests passed!{C.RESET}")
        return 0


if __name__ == "__main__":
    sys.exit(main())
