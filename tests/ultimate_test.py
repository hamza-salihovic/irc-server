#!/usr/bin/env python3
"""Ultimate ft_irc functional + optional Valgrind audit.

Covers registration state machine, CAP, nicks/casemap, framing,
umode stub, channel modes (i/t/k/o/l), key privacy, abrupt disconnect,
PRIVMSG broadcast, and a small multi-client stress pass.

Usage:
  python3 tests/ultimate_test.py              # functional only
  python3 tests/ultimate_test.py --valgrind   # under memcheck (slow)
  python3 tests/ultimate_test.py --port 6700 --password pass

Exit 0 = all checks pass (and Valgrind clean if --valgrind).
"""
from __future__ import print_function

import argparse
import os
import select
import signal
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "ircserv")
DEFAULT_PORT = 6700
DEFAULT_PASS = "pass"
VG_LOG = os.path.join(ROOT, "valgrind_final.log")

HOST = "127.0.0.1"
PASS = DEFAULT_PASS
PORT = DEFAULT_PORT
UNDER_VG = False

R = []


def check(name, cond, detail=""):
    ok = bool(cond)
    R.append((name, ok, detail))
    tag = "PASS" if ok else "FAIL"
    extra = (" | " + detail) if (detail and not ok) else ""
    print("[%s] %s%s" % (tag, name, extra))
    return ok


class C(object):
    def __init__(self):
        self.s = socket.create_connection((HOST, PORT), 8)
        self.s.setblocking(False)
        self.buf = b""
        self.closed = False

    def send(self, d):
        if isinstance(d, str) and not d.endswith("\r\n"):
            d += "\r\n"
        data = d.encode() if isinstance(d, str) else d
        try:
            self.s.sendall(data)
        except Exception:
            self.closed = True
            raise

    def send_raw(self, d):
        self.s.sendall(d if isinstance(d, bytes) else d.encode())

    def recv(self, t=None):
        if t is None:
            t = 1.5 if UNDER_VG else 0.9
        end = time.time() + t
        while time.time() < end:
            r, _, _ = select.select([self.s], [], [], max(0.0, end - time.time()))
            if not r:
                continue
            try:
                chunk = self.s.recv(8192)
            except BlockingIOError:
                continue
            except Exception:
                self.closed = True
                break
            if not chunk:
                self.closed = True
                break
            self.buf += chunk
        text = self.buf.decode("utf-8", "replace")
        self.buf = b""
        return text

    def close(self):
        try:
            self.s.close()
        except Exception:
            pass

    def hard_close(self):
        try:
            os.close(self.s.fileno())
        except Exception:
            try:
                self.s.close()
            except Exception:
                pass


def reg(c, nick, user=None, password=None, wait=None):
    user = user or nick[:8]
    password = PASS if password is None else password
    if wait is None:
        wait = 2.0 if UNDER_VG else 1.0
    c.send("PASS %s" % password)
    c.send("NICK %s" % nick)
    c.send("USER %s 0 * :%s" % (user, nick))
    return c.recv(wait)


def port_free(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    try:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        s.bind((HOST, port))
        return True
    except OSError:
        return False
    finally:
        s.close()


def start_server(port, password, valgrind, vg_log):
    if not os.path.isfile(BIN) or not os.access(BIN, os.X_OK):
        raise SystemExit("missing binary: %s (run `make` first)" % BIN)
    if not port_free(port):
        raise SystemExit("port %s busy" % port)

    if valgrind:
        cmd = [
            "valgrind",
            "--leak-check=full",
            "--show-leak-kinds=all",
            "--track-origins=yes",
            "--errors-for-leak-kinds=all",
            "--error-exitcode=42",
            "--log-file=%s" % vg_log,
            BIN,
            str(port),
            password,
        ]
    else:
        cmd = [BIN, str(port), password]

    logf = open(os.path.join(ROOT, "ultimate_server.log"), "w")
    proc = subprocess.Popen(
        cmd,
        cwd=ROOT,
        stdout=logf,
        stderr=subprocess.STDOUT,
        preexec_fn=os.setsid,
    )
    # wait until accept works
    deadline = time.time() + (45.0 if valgrind else 5.0)
    last_err = None
    while time.time() < deadline:
        if proc.poll() is not None:
            logf.flush()
            raise SystemExit("server exited early rc=%s" % proc.returncode)
        try:
            s = socket.create_connection((HOST, port), 0.3)
            s.close()
            return proc, logf
        except Exception as e:
            last_err = e
            time.sleep(0.15)
    stop_server(proc, logf)
    raise SystemExit("server did not become ready: %s" % last_err)


def stop_server(proc, logf):
    if proc is None:
        return None
    rc = proc.poll()
    if rc is None:
        try:
            os.killpg(os.getpgid(proc.pid), signal.SIGINT)
        except Exception:
            try:
                proc.send_signal(signal.SIGINT)
            except Exception:
                pass
        # Valgrind needs time to dump
        for _ in range(100):
            rc = proc.poll()
            if rc is not None:
                break
            time.sleep(0.1)
        if proc.poll() is None:
            try:
                os.killpg(os.getpgid(proc.pid), signal.SIGKILL)
            except Exception:
                proc.kill()
            proc.wait()
            rc = proc.returncode
    try:
        logf.close()
    except Exception:
        pass
    return rc


def parse_valgrind(path):
    if not os.path.isfile(path):
        return False, "missing log %s" % path
    text = open(path, "r").read()
    ok = (
        "ERROR SUMMARY: 0 errors from 0 contexts" in text
        and (
            "All heap blocks were freed -- no leaks are possible" in text
            or "in use at exit: 0 bytes in 0 blocks" in text
        )
    )
    # pull a few lines for display
    lines = []
    for key in ("HEAP SUMMARY", "in use at exit", "total heap usage",
                "All heap blocks", "ERROR SUMMARY"):
        for line in text.splitlines():
            if key in line:
                lines.append(line.strip())
                break
    return ok, "\n".join(lines) if lines else text[-500:]


def run_suite():
    print("======== ULTIMATE SUITE ========")
    print("target %s:%s password=%r valgrind=%s" % (HOST, PORT, PASS, UNDER_VG))

    print("--- 1 Registration ---")
    c = C()
    c.send("NICK hacker")
    c.send("USER h 0 * :H")
    o = c.recv()
    check("1.1 pre-PASS NICK/USER -> 451", "451" in o and "001" not in o, repr(o[:160]))
    c.close()

    c = C()
    c.send("PASS wrong")
    o = c.recv()
    check("1.2 wrong PASS -> 464", "464" in o, repr(o[:160]))
    time.sleep(0.3)
    dead = False
    try:
        c.send("NICK x")
        c.recv(0.5)
        c.s.setblocking(True)
        c.s.settimeout(0.4)
        try:
            dead = c.s.recv(1) == b""
        except Exception:
            dead = True
    except Exception:
        dead = True
    check("1.2 wrong PASS disconnects", dead)
    c.close()

    c = C()
    o = reg(c, "user1", "u1")
    check("1.3 register 001-004", all(x in o for x in ("001", "002", "003", "004")), repr(o[:200]))
    c.send("USER u1 0 * :U")
    o = c.recv()
    check("1.3 re-USER 462", "462" in o)
    c.send("PASS " + PASS)
    o = c.recv()
    check("1.3 re-PASS 462", "462" in o)
    c.close()

    c = C()
    c.send("CAP LS 302")
    c.send("PASS " + PASS)
    c.send("NICK irssi_u")
    c.send("USER i 0 * :I")
    o = c.recv(1.5 if UNDER_VG else 1.0)
    check("1.4 CAP hold (LS, no 001)", "CAP * LS :" in o and "001" not in o, repr(o[:220]))
    c.send("CAP END")
    o = c.recv(1.5 if UNDER_VG else 1.0)
    check("1.4 CAP END welcome", all(x in o for x in ("001", "002", "003", "004")), repr(o[:250]))
    c.close()

    print("--- 2 Nicks / casemap ---")
    c = C()
    c.send("PASS " + PASS)
    c.recv(0.4)
    for bad in ("123bad", "#bad", "-Bob", "abcdefghij", "a@b", "a!b"):
        c.send("NICK %s" % bad)
        o = c.recv(0.7)
        check("2.1 432 %r" % bad, "432" in o, repr(o[:100]))
    c.send("NICK")
    o = c.recv(0.7)
    check("2.1 empty NICK 431/432", "431" in o or "432" in o, repr(o[:100]))
    c.send("NICK goodnick")
    c.send("USER g 0 * :G")
    o = c.recv()
    check("2.1 valid welcome", "001" in o and "goodnick" in o)
    c.close()

    c1 = C()
    check("2.2 [Test]", "001" in reg(c1, "[Test]", "a"))
    c2 = C()
    c2.send("PASS " + PASS)
    c2.send("NICK {Test}")
    o = c2.recv()
    check("2.2 {Test} 433", "433" in o)
    c1.close()
    c2.close()

    c3 = C()
    check("2.2 Foo|Bar", "001" in reg(c3, "Foo|Bar", "c"))
    c4 = C()
    c4.send("PASS " + PASS)
    c4.send("NICK Foo\\Bar")
    o = c4.recv()
    check("2.2 Foo\\Bar 433", "433" in o)
    c3.close()
    c4.close()

    print("--- 3 Buffering / disconnect / umode stub ---")
    c = C()
    # Ctrl+D-style fragments of "PASS <password>\r\n"
    line = "PASS %s\r\n" % PASS
    mid = max(2, len(line) // 3)
    c.send_raw(line[:mid].encode())
    time.sleep(0.15)
    c.send_raw(line[mid: mid * 2].encode())
    time.sleep(0.15)
    c.send_raw(line[mid * 2:].encode())
    time.sleep(0.1)
    c.send_raw(b"NICK fragy\r\nUSER f 0 * :F\r\n")
    o = c.recv(1.8 if UNDER_VG else 1.2)
    check("3.1 fragmented PASS", "001" in o and "fragy" in o, repr(o[:200]))
    c.close()

    c = C()
    c.send_raw(("PASS %s\r\nNICK concat1\r\nUSER u 0 * :U\r\n" % PASS).encode())
    o = c.recv()
    check("3.2 concat packet", all(x in o for x in ("001", "002", "003", "004")))
    c.close()

    a = C()
    b = C()
    reg(a, "UA", "ua")
    reg(b, "UB", "ub")
    a.send("JOIN #audit")
    b.send("JOIN #audit")
    a.recv()
    b.recv()
    b.hard_close()
    time.sleep(0.6 if UNDER_VG else 0.4)
    a.send("PRIVMSG #audit :still here?")
    a.recv()
    p = C()
    check("3.3 abrupt leave no crash", "001" in reg(p, "stillup", "su"))
    a.close()
    p.close()

    c = C()
    reg(c, "umode", "um")
    c.send("MODE umode")
    o = c.recv()
    check("3.4 umode query empty +", "221" in o and "+i" not in o, repr(o[:120]))
    check("3.4 umode is '+'", "221 umode +" in o or o.replace("\r\n", "").endswith("+"), repr(o[:120]))
    c.send("MODE umode +i")
    o = c.recv(0.6)
    check("3.4 umode set silent (no MODE echo)", "MODE" not in o and "221" not in o, repr(o[:120]))
    c.close()

    print("--- 4 Channels / modes ---")
    A = C()
    B = C()
    C3 = C()
    reg(A, "OpA", "oa")
    reg(B, "UserB2", "ub")
    reg(C3, "UserC2", "uc")
    A.send("JOIN #channel")
    o = A.recv()
    check("4.0 create @op", "353" in o and "@OpA" in o, repr(o[:180]))
    B.send("JOIN #channel")
    B.recv()
    A.recv(0.4)

    A.send("MODE #channel +t")
    A.recv(0.5)
    B.send("TOPIC #channel")
    o = B.recv()
    check("4.1 topic query 331", "331" in o)
    B.send("TOPIC #channel :x")
    o = B.recv()
    check("4.1 non-op 482", "482" in o)

    B.send("PART #channel")
    B.recv(0.4)
    A.recv(0.4)
    A.send("MODE #channel +k secretpass")
    A.recv(0.5)
    B.send("JOIN #channel")
    o = B.recv()
    check("4.2 no key 475", "475" in o)
    B.send("JOIN #channel secretpass")
    o = B.recv()
    check("4.2 key join", ("JOIN" in o or "353" in o) and "475" not in o)
    A.recv(0.4)

    A.send("MODE #channel +l 2")
    A.recv(0.5)
    C3.send("JOIN #channel secretpass")
    o = C3.recv()
    check("4.3 full 471", "471" in o)

    A.send("MODE #channel -l")
    A.send("MODE #channel -k")
    A.recv(0.5)
    B.send("PART #channel")
    B.recv(0.4)
    A.recv(0.4)
    A.send("MODE #channel +i")
    A.recv(0.5)
    B.send("JOIN #channel")
    o = B.recv()
    check("4.4 invite-only 473", "473" in o)
    A.send("INVITE UserB2 #channel")
    time.sleep(0.25)
    inv = B.recv(0.7) + A.recv(0.5)
    check("4.4 INVITE", "INVITE" in inv or "341" in inv, repr(inv[:160]))
    B.send("JOIN #channel")
    o = B.recv()
    check("4.4 join after invite", ("JOIN" in o or "353" in o) and "473" not in o)
    A.recv(0.4)

    A.send("MODE #channel +o UserB2")
    time.sleep(0.25)
    mo = A.recv(0.7) + B.recv(0.7)
    check("4.5 +o", "MODE" in mo or "+o" in mo, repr(mo[:180]))
    B.send("KICK #channel OpA :bye")
    time.sleep(0.25)
    ko = A.recv(0.7) + B.recv(0.7)
    check("4.5 kick by new op", "KICK" in ko, repr(ko[:180]))

    Op = C()
    Out = C()
    Mem = C()
    reg(Op, "OpK", "ok")
    reg(Out, "OutX", "ox")
    reg(Mem, "MemX", "mx")
    Op.send("JOIN #sec")
    Op.recv()
    Op.send("MODE #sec +k hunter2")
    Op.recv(0.5)
    Op.send("MODE #sec")
    o = Op.recv()
    check("4.6 member/op sees key", "324" in o and "hunter2" in o, repr(o[:160]))
    Out.send("MODE #sec")
    o = Out.recv()
    check("4.6 outsider no key leak", "324" in o and "hunter2" not in o and "+k" in o, repr(o[:160]))
    Mem.send("JOIN #sec hunter2")
    Mem.recv()
    Mem.send("MODE #sec")
    o = Mem.recv()
    check("4.6 member sees key", "hunter2" in o, repr(o[:160]))

    P1 = C()
    P2 = C()
    reg(P1, "P1", "p1")
    reg(P2, "P2", "p2")
    P1.send("JOIN #pm")
    P2.send("JOIN #pm")
    P1.recv()
    P2.recv()
    P1.send("PRIVMSG #pm :hello all")
    time.sleep(0.25)
    o = P2.recv()
    check("4.7 PRIVMSG broadcast", "hello all" in o and "PRIVMSG #pm" in o, repr(o[:180]))

    clients = []
    ok_n = 0
    for i in range(12):
        x = C()
        nick = "s%02d" % i
        o = reg(x, nick, "u%d" % i, wait=(2.5 if UNDER_VG else 1.2))
        if "001" in o:
            ok_n += 1
            x.send("JOIN #stress")
            x.recv(0.5)
            clients.append(x)
        else:
            x.close()
    check("5.0 stress register 12 clients", ok_n == 12, "got %d" % ok_n)
    if clients:
        clients[0].send("PRIVMSG #stress :wave")
        time.sleep(0.5 if UNDER_VG else 0.3)
        saw = 0
        for x in clients[1:]:
            if "wave" in x.recv(0.6):
                saw += 1
        check("5.1 stress broadcast received", saw >= 8, "saw=%d" % saw)
    for x in clients:
        x.close()

    for x in (A, B, C3, Op, Out, Mem, P1, P2):
        try:
            x.close()
        except Exception:
            pass

    print("======== SUMMARY ========")
    passed = sum(1 for _, ok, _ in R if ok)
    failed = [(n, d) for n, ok, d in R if not ok]
    print("%d/%d PASS" % (passed, len(R)))
    for n, d in failed:
        print("FAIL: %s :: %s" % (n, d))
    return len(failed) == 0


def main():
    global PORT, PASS, UNDER_VG

    ap = argparse.ArgumentParser(description="Ultimate ft_irc test suite")
    ap.add_argument("--port", type=int, default=DEFAULT_PORT)
    ap.add_argument("--password", default=DEFAULT_PASS)
    ap.add_argument("--valgrind", action="store_true", help="run server under memcheck")
    ap.add_argument("--vg-log", default=VG_LOG, help="valgrind log path")
    ap.add_argument("--no-build-check", action="store_true")
    args = ap.parse_args()

    PORT = args.port
    PASS = args.password
    UNDER_VG = args.valgrind

    if not args.no_build_check and not (os.path.isfile(BIN) and os.access(BIN, os.X_OK)):
        print("Building ircserv...", file=sys.stderr)
        r = subprocess.call(["make", "-s"], cwd=ROOT)
        if r != 0:
            return 2

    if args.valgrind:
        try:
            subprocess.check_call(["valgrind", "--version"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:
            print("valgrind not available", file=sys.stderr)
            return 2
        if os.path.isfile(args.vg_log):
            os.remove(args.vg_log)

    proc = None
    logf = None
    try:
        proc, logf = start_server(PORT, PASS, args.valgrind, args.vg_log)
        func_ok = run_suite()
    finally:
        rc = stop_server(proc, logf)

    vg_ok = True
    if args.valgrind:
        print("======== VALGRIND ========")
        vg_ok, summary = parse_valgrind(args.vg_log)
        print(summary)
        check("V.1 valgrind clean (0 leaks, 0 errors)", vg_ok, summary.replace("\n", " | "))
        check("V.2 server exit code 0", rc == 0, "rc=%s" % rc)
        print("log: %s" % args.vg_log)

    print("======== FINAL ========")
    passed = sum(1 for _, ok, _ in R if ok)
    failed = sum(1 for _, ok, _ in R if not ok)
    print("%d/%d PASS (func_ok=%s vg_ok=%s server_rc=%s)" % (
        passed, len(R), func_ok, vg_ok, rc))
    return 0 if (func_ok and vg_ok and (rc == 0 or rc is None)) else 1


if __name__ == "__main__":
    sys.exit(main())
