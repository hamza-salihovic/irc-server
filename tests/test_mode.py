import socket, time

def connect(nick="testuser"):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.connect(("127.0.0.1", 6670))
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

c1 = connect("alice")
c1.sendall(b"JOIN #modetest\r\n")
time.sleep(0.3)
drain(c1)

# Query with no modes
c1.sendall(b"MODE #modetest\r\n")
time.sleep(0.3)
print("1. MODE query (no modes):", repr(recv_all(c1, 1)))

# Set +i
c1.sendall(b"MODE #modetest +i\r\n")
time.sleep(0.3)
print("2. MODE +i reply:", repr(recv_all(c1, 1)))

# Query again
c1.sendall(b"MODE #modetest\r\n")
time.sleep(0.3)
print("3. MODE query (after +i):", repr(recv_all(c1, 1)))

# Set +k with key
c1.sendall(b"MODE #modetest +k secretkey\r\n")
time.sleep(0.3)
print("4. MODE +k reply:", repr(recv_all(c1, 1)))

# Query again
c1.sendall(b"MODE #modetest\r\n")
time.sleep(0.3)
print("5. MODE query (after +i+k):", repr(recv_all(c1, 1)))

# Set +l with limit
c1.sendall(b"MODE #modetest +l 10\r\n")
time.sleep(0.3)
print("6. MODE +l reply:", repr(recv_all(c1, 1)))

# Query again
c1.sendall(b"MODE #modetest\r\n")
time.sleep(0.3)
print("7. MODE query (after +i+k+l):", repr(recv_all(c1, 1)))

c1.close()
