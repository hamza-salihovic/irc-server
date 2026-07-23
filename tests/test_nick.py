#!/usr/bin/env python3
import socket
import sys
import time
import subprocess

def test_nick_broadcast():
    port = 6669
    server = "localhost"
    
    # Start server in background
    server_proc = subprocess.Popen(["./ircserv", str(port), "mypassword"], 
                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    time.sleep(1)
    
    try:
        # Client 1
        s1 = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s1.settimeout(5)
        s1.connect((server, port))
        
        s1.send(b"PASS mypassword\r\n")
        s1.send(b"NICK user1\r\n")
        s1.send(b"USER user1 0 * :realname\r\n")
        time.sleep(0.5)
        
        s1.send(b"JOIN #test\r\n")
        time.sleep(0.5)
        
        # Client 2
        s2 = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s2.settimeout(5)
        s2.connect((server, port))
        
        s2.send(b"PASS mypassword\r\n")
        s2.send(b"NICK user2\r\n")
        s2.send(b"USER user2 0 * :realname\r\n")
        time.sleep(0.5)
        
        s2.send(b"JOIN #test\r\n")
        time.sleep(0.5)
        
        # Client 1 changes nick
        s1.send(b"NICK user1new\r\n")
        time.sleep(0.5)
        
        # Read responses from both clients
        s1.settimeout(2)
        s2.settimeout(2)
        
        print("=== Client 1 (user1 -> user1new) ===")
        try:
            while True:
                data = s1.recv(4096)
                if not data:
                    break
                print(repr(data))
        except socket.timeout:
            pass
        
        print("\n=== Client 2 (user2 watching) ===")
        try:
            while True:
                data = s2.recv(4096)
                if not data:
                    break
                print(repr(data))
        except socket.timeout:
            pass
        
        s1.close()
        s2.close()
        
    finally:
        server_proc.terminate()
        server_proc.wait(timeout=2)

if __name__ == "__main__":
    test_nick_broadcast()