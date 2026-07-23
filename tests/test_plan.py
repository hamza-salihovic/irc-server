#!/usr/bin/env python3
"""Tests for plan.md features: NICK broadcast, MODE query, NOTICE, silent unknown commands."""
import socket
import time

PORT = 6670

def connect(nick="testuser"):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.connect(("127.0.0.1", PORT))
    s.sendall(b"PASS mypassword\r\n")
    s.sendall(("NICK " + nick + "\r\n").encode())
    s.sendall(b"USER testuser 0 * :Test User\r\n")
    time.sleep(0.3)
    drain(s)
    return s

def drain(s, timeout=2):
    s.settimeout(timeout)
    try:
        while True:
            data = s.recv(4096)
            if not data:
                break
    except:
        pass
    s.settimeout(None)

def recv_all(s, timeout=1):
    s.settimeout(timeout)
    buf = b""
    try:
        while True:
            data = s.recv(4096)
            if not data:
                break
            buf += data
    except:
        pass
    s.settimeout(None)
    return buf.decode(errors='replace')

# Test 1: NICK broadcast
print("=== Test 1: NICK change broadcast ===")
c1 = connect("user1")
c2 = connect("user2")
c1.sendall(b"JOIN #planchan\r\n")
time.sleep(0.2)
c2.sendall(b"JOIN #planchan\r\n")
time.sleep(0.2)
drain(c1)
drain(c2)

c1.sendall(b"NICK newnick\r\n")
time.sleep(0.3)

c1_reply = recv_all(c1, 1)
print("c1 received: %r" % c1_reply)
if "NICK newnick" in c1_reply:
    print("PASS: c1 sees own NICK change")
else:
    print("FAIL: c1 does not see own NICK change")

c2_reply = recv_all(c2, 1)
print("c2 received: %r" % c2_reply)
if "NICK newnick" in c2_reply:
    print("PASS: c2 sees c1's NICK change")
else:
    print("FAIL: c2 does not see c1's NICK change")

# Test 2: MODE query
print("\n=== Test 2: MODE query ===")
c1.sendall(b"MODE #planchan\r\n")
time.sleep(0.3)
mode_reply = recv_all(c1, 1)
print("MODE query reply: %r" % mode_reply)
if "324" in mode_reply:
    print("PASS: MODE query returns RPL_CHANNELMODEIS (324)")
else:
    print("FAIL: MODE query does not return 324")

c1.sendall(b"MODE #planchan +i\r\n")
time.sleep(0.3)
drain(c1)
drain(c2)
c1.sendall(b"MODE #planchan\r\n")
time.sleep(0.3)
mode_reply2 = recv_all(c1, 1)
print("MODE query after +i: %r" % mode_reply2)
if "324" in mode_reply2 and "+i" in mode_reply2:
    print("PASS: MODE query shows +i after setting it")
else:
    print("FAIL: MODE query doesn't show +i")

# Test 3: NOTICE
print("\n=== Test 3: NOTICE command ===")
c1.sendall(b"NOTICE #planchan :notice hello\r\n")
time.sleep(0.3)
notice_reply = recv_all(c2, 1)
print("c2 received NOTICE: %r" % notice_reply)
if "NOTICE" in notice_reply and "notice hello" in notice_reply:
    print("PASS: c2 receives NOTICE from c1")
else:
    print("FAIL: c2 does not receive NOTICE")

c1.sendall(b"NOTICE nonexistent :hello\r\n")
time.sleep(0.3)
notice_err = recv_all(c1, 1)
print("c1 NOTICE to nonexistent: %r" % notice_err)
if "421" not in notice_err and "401" not in notice_err:
    print("PASS: NOTICE to nonexistent nick is silent")
else:
    print("FAIL: NOTICE to nonexistent nick returns error")

# Test 4: Unknown command is silent (no 421)
print("\n=== Test 4: Unknown command handling ===")
c1.sendall(b"WHOIS user1\r\n")
time.sleep(0.3)
unknown_reply = recv_all(c1, 1)
print("WHOIS reply: %r" % unknown_reply)
if "421" not in unknown_reply:
    print("PASS: Unknown command (WHOIS) does not return 421")
else:
    print("FAIL: Unknown command still returns 421")

c1.close()
c2.close()
print("\nAll manual tests done!")
