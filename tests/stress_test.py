#!/usr/bin/env python3
import socket
import time
import sys

SERVER_IP = "127.0.0.1"
PORT = 6667
PASSWORD = "password"

def run_test():
    print("[*] Connecting Zombie Client (Client A)...")
    sock_a = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock_a.connect((SERVER_IP, PORT))
    
    # Send partial data and deliberately withhold the newline
    sock_a.send(b"PASS partial_data_no_newline")
    print("[*] Client A stalled. Sleeping for 2 seconds...")
    time.sleep(2)

    print("[*] Connecting Active Client (Client B)...")
    sock_b = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock_b.settimeout(1.0) # 1 second timeout to catch hangs
    
    try:
        sock_b.connect((SERVER_IP, PORT))
        # Attempt immediate full registration
        sock_b.send(f"PASS {PASSWORD}\r\nNICK clientB\r\nUSER b 0 * :b\r\n".encode())
        
        # Check if the server responds right away
        response = sock_b.recv(1024)
        print(f"[+] Success! Client B received response while Client A was stalled:\n{response.decode()}")
    except socket.timeout:
        print("[X] FAILURE: Client B timed out! The server is blocked by Client A.")
        sys.exit(1)
    finally:
        sock_a.close()
        sock_b.close()

if __name__ == "__main__":
    run_test()