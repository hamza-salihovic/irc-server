#!/usr/bin/env python3
"""ft_irc regression suite for audited bugs F1-F5 + F8.

Each test launches its own ircserv (ASan exitcode=99) on a unique port,
drives one bug scenario over raw sockets, and asserts the fixed behavior.
Run: python3 tests/regression.py   (exit 0 = all pass, 1 = any fail)
"""
import socket, subprocess, time, os, signal, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN  = os.path.join(ROOT, "ircserv")
PW   = "pw"

def start(port):
    env = dict(os.environ)
    env["ASAN_OPTIONS"] = "detect_leaks=0:abort_on_error=0:exitcode=99"
    p = subprocess.Popen([BIN, str(port), PW],
                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
    time.sleep(1.0)
    return p

def stop(p):
    if p.poll() is None:
        p.send_signal(signal.SIGINT); time.sleep(0.3)
        if p.poll() is None:
            p.kill()

class C:
    def __init__(self, port):
        self.s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.s.connect(("127.0.0.1", port)); self.buf = ""
    def send(self, line):
        self.s.sendall((line + "\r\n").encode()); return self
    def reg(self, nick):
        self.send("PASS " + PW); self.send("NICK " + nick)
        self.send("USER " + nick + " 0 * :real"); time.sleep(0.25); return self.recv()
    def recv(self, t=0.5):
        self.s.settimeout(t); out = ""
        try:
            while True:
                d = self.s.recv(4096)
                if not d: break
                out += d.decode(errors="replace")
        except OSError:
            pass
        return out
    def close(self):
        try: self.s.close()
        except OSError: pass

def check(cond, msg):
    print(("  PASS " if cond else "  FAIL ") + msg)
    return cond

def test_F1_uaf_abrupt_disconnect(port=6801):
    print("F1: abrupt disconnect must not crash server")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("alice"); a.send("JOIN #r"); time.sleep(0.2); a.recv()
        b = C(port); b.reg("bob");   b.send("JOIN #r"); time.sleep(0.2); b.recv(); a.recv()
        b.s.close(); time.sleep(0.5)                 # abrupt TCP close, no QUIT
        a.send("PRIVMSG #r :still alive?"); time.sleep(0.5)
        got = a.recv()
        ok &= check(p.poll() is None, "server survives broadcast after abrupt drop")
        ok &= check("QUIT" in got, "remaining member sees synthesized QUIT for dropped peer")
        a.close()
    finally:
        stop(p)
    return ok

def test_F2_op_survives_nick_change(port=6802):
    print("F2: operator status survives NICK change")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("alice"); a.send("JOIN #o"); time.sleep(0.2); a.recv()
        a.send("NICK alice2"); time.sleep(0.3); a.recv()
        a.send("MODE #o +t"); time.sleep(0.3); r = a.recv()
        ok &= check("482" not in r, "op keeps privileges after renick (no 482)")
        a.close()
    finally:
        stop(p)
    return ok

def test_F3_op_cleared_on_rejoin(port=6803):
    print("F3: operator status cleared on PART + rejoin")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("alice"); a.send("JOIN #s"); time.sleep(0.2); a.recv()
        b = C(port); b.reg("bob");   b.send("JOIN #s"); time.sleep(0.2); b.recv(); a.recv()
        a.send("MODE #s +o bob"); time.sleep(0.3); a.recv(); b.recv()
        b.send("PART #s"); time.sleep(0.3); b.recv(); a.recv()
        b.send("JOIN #s"); time.sleep(0.3); b.recv(); a.recv()
        b.send("MODE #s +t"); time.sleep(0.3); r = b.recv()
        ok &= check("482" in r, "rejoined ex-op is a plain member (gets 482)")
        a.close(); b.close()
    finally:
        stop(p)
    return ok

def test_F4_invite_survives_nick_change(port=6804):
    print("F4: invite survives invitee NICK change")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("alice"); a.send("JOIN #inv"); time.sleep(0.2); a.recv()
        a.send("MODE #inv +i"); time.sleep(0.2); a.recv()
        b = C(port); b.reg("bob")
        a.send("INVITE bob #inv"); time.sleep(0.3); a.recv(); b.recv()
        b.send("NICK bobby"); time.sleep(0.3); b.recv()
        b.send("JOIN #inv"); time.sleep(0.3); r = b.recv()
        ok &= check("473" not in r and "JOIN #inv" in r, "invited user joins after renick")
        a.close(); b.close()
    finally:
        stop(p)
    return ok

def test_F5_nick_validation(port=6805):
    print("F5: invalid nicknames rejected with 432")
    p = start(port); ok = True
    try:
        for nk in ["1abc", "ab#cd", "!bad", "a,b", "n" * 40]:
            c = C(port)
            c.send("PASS " + PW); c.send("NICK " + nk); c.send("USER u 0 * :x")
            time.sleep(0.25); r = c.recv()
            ok &= check("432" in r and "001" not in r, "reject nick %r" % nk)
            c.close()
        # a valid nick still registers
        c = C(port); r = c.reg("Good_Nick-1")
        ok &= check("001" in r, "valid nick still registers")
        c.close()
    finally:
        stop(p)
    return ok

def test_F8_mode_deop_no_crash(port=6806):
    print("F8: MODE -o on sole operator entry must not crash server")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("alice"); a.send("JOIN #d"); time.sleep(0.2); a.recv()
        b = C(port); b.reg("bob");   b.send("JOIN #d"); time.sleep(0.2); b.recv(); a.recv()
        a.send("MODE #d +o bob"); time.sleep(0.3); a.recv(); b.recv()
        a.send("MODE #d -o bob"); time.sleep(0.5)
        ok &= check(p.poll() is None, "server survives MODE -o (no iterator UB)")
        if p.poll() is None:
            b.send("MODE #d +t"); time.sleep(0.3); r = b.recv()
            ok &= check("482" in r, "de-opped bob is a plain member (gets 482)")
        a.close(); b.close()
    finally:
        stop(p)
    return ok

def test_F6_case_insensitive_nick(port=6807):
    print("F6: nick collision is case-insensitive")
    p = start(port); ok = True
    try:
        a = C(port); a.reg("Alice")
        b = C(port)
        b.send("PASS " + PW); b.send("NICK alice"); b.send("USER u 0 * :x")
        time.sleep(0.25); r = b.recv()
        ok &= check("433" in r and "001" not in r, "nick 'alice' collides with 'Alice' (433)")
        # also test special-char folding: [ -> {  ] -> }  \ -> |  ~ -> `
        b2 = C(port)
        b2.send("PASS " + PW); b2.send("NICK [bracket"); b2.send("USER u 0 * :x")
        time.sleep(0.25); r2 = b2.recv()
        ok &= check("001" in r2, "nick '[bracket' registers (valid special char)")
        b3 = C(port)
        b3.send("PASS " + PW); b3.send("NICK {bracket"); b3.send("USER u 0 * :x")
        time.sleep(0.25); r3 = b3.recv()
        ok &= check("433" in r3 and "001" not in r3, "nick '{bracket' collides with '[bracket' (folding)")
        a.close(); b.close(); b2.close(); b3.close()
    finally:
        stop(p)
    return ok


TESTS = [test_F1_uaf_abrupt_disconnect, test_F2_op_survives_nick_change,
         test_F3_op_cleared_on_rejoin, test_F4_invite_survives_nick_change,
         test_F5_nick_validation, test_F6_case_insensitive_nick,
         test_F8_mode_deop_no_crash]

if __name__ == "__main__":
    if not os.path.exists(BIN):
        print("ircserv not built; run `make` first."); sys.exit(2)
    results = [t() for t in TESTS]
    total, passed = len(results), sum(1 for r in results if r)
    print("\n%d/%d test groups passed" % (passed, total))
    sys.exit(0 if passed == total else 1)
