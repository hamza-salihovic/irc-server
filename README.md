*This project has been created as part of the 42 curriculum by vpoka, hasaliho and kmautner.*

# ft_irc

## Table of contents

- [Description](#description)
- [Instructions](#instructions)
- [Technical choices](#technical-choices)
- [Resources](#resources)

## Description

This project aims to create a simple IRC server in C++98 to which multiple clients can connect at the same time to chat with each other with no significant delay. Internet Relay Chat (IRC) is one of, if not the oldest live internet chat protocol, allowing users to connect to a server and exchange messages across the world wide web in real time. The protocol is very simple, operating on text-based commands to convey information. 

### Goals

To make a functioning IRC server we had to overcome several challenges:
- Perform simultaneous I/O operations on multiple file descriptors without blocking
- Parse incoming data according to the rules of the IRC protocol [^1] [^2]
- Manage an intense workload across multiple people to increase productivity and individual performance

To overcome these challenges we came up with the following solutions:
- Use the `epoll` API to check for the I/O availability of open sockets before performing read or write operations on them
- Build a deep understanding of the IRC protocol [^1] [^2] through reading documentation and interacting with existing IRC software
- Blame Viktor

## Instructions

On a machine where you want to host the IRC server, execute these steps:

1. Clone the repo
	- e.g. `git clone <ssh_link> repo`

2. Move into the folder
	- e.g. `cd repo`

3. Compile the files
	- e.g. `make`
	> *all compilation options are listed in the [compilation section](#compilation)*

4. Execute the program
	- i.e. `./ircserv [port [password]]`
	> *examples of how to execute the program correctly are listed in the [execution section](#execution)*

5. Connect with an IRC client
	> we recommend `irssi` as a client, as this is the only one we tested it with.

To simplify the process, this form will generate a completet download and create a command from your ssh link.

<form action="" id= "form" style="padding: 5px;background-color: grey">
	<label for="git-ssh" style="color: white">The repo's SSH link:</label><br>
	<input type="text" id="git-ssh" name="git-ssh" style="background-color: white;color: black"><br>
	<input type="button" value="Submit" onclick="generateCommand()" style="background-color: green;color: black;margin-top: 5px"><br>
	<label for="commandOutput" style="color:white">Generated command:</label><br>
	<p id="commandOutput" style="background-color: white;color: black"></p>
</form>

<script>
	function generateCommand() {
		var form = document.getElementById("form");
		var output = document.getElementById("commandOutput");
		var command = "git clone ";
		var commandEnd = " ft_irc && cd ft_irc && make && make clean";
	
		command += form[0].value + commandEnd;
		output.innerHTML = command
	}
</script>

### Compilation

IMPORTANT: This project was only tested on Ubuntu and Nobara linux. It is not guaranteed to compile or run correctly on other operating systems!

To compile simply run the Makefile with no rule specified.
```bash
make
```

Full breakdown of the Makefile's rules:
- `make`
	- the same as `make all`
- `make all`
	- creates the subdir 'build'
	- compiles all source files, saves them in the build directory, with these main flags:
		- `-Wall -Wextra -Werror` - to catch obvious errors
		- `-std=c++98` - to enforce the C++98 standard
		- `-MD -MP` - to generate dependency files
	- creates the executable file using the compiled source files
- `make clean`
	- cleans up the project root by removing the 'build' directory and its contents
- `make fclean`
	- executes the 'clean' rule
	- removes the executable file
- `make re`
	- executes the 'fclean' rule
	- executes the 'all' rule
- `make analyze`
	- runs the c++ static analyzer on the codebase

### Execution

To start the server simply run the executable like follows: `./ircserv [port [password]]`.

Expected arguments:
- **port** -> the port number on which your IRC server will be listening for incoming IRC connections.
	- usable ports: [1024, 49151] [^3][^4]
	- If this argument is omitted it will default to 65505.
- **password** -> the connection password. It will be needed by any IRC client that tries to connect to your server.
	- If this argument is omitted it will default to not needing a password.

#### Examples

```bash
./ircserv 2222 pass123
# or
./ircserv 4221 hello0FORD_cook
```

### Bonus

#### File Transfer

File transfer in IRC is handled entirely on the client side, typically via the DCC (Direct Client-to-Client) protocol. The server's only role is to relay the negotiation messages between the two clients. Once the connection is established, the file is sent directly from one client to the other.

Therefore, to transfer files you only need an IRC client that supports this feature on both ends. The server requires no special support. To learn more about how it works, you can read about how `Irssi`[^5] handles it here.[^6]

## Technical choices

While we originally wanted to use `poll()` for our I/O operations, we later switched to the unix-exclusive `epoll()` API as it offers more advanced tools and saves us from having to give poll a list of sockets every call as it keeps track of them in an internal list.

- client(s) tested with our server
	- `Irssi` [^5]
	- `nc` - with the `-C` flag

## Resources

### AI usage

#### vpoka

- for general research on what an IRC server/client is.
- helping understand the different rules implied by the RFCs
- identify issues in the code
- help in documenting code
- generate commit messages :sloth:

### Links

- [RFC 1459 - First IRC related RFC](https://datatracker.ietf.org/doc/html/rfc1459)
- [RFC 2810 - Architecture](https://datatracker.ietf.org/doc/html/rfc2810)
- [RFC 2811 - Channel Management](https://datatracker.ietf.org/doc/html/rfc2811)
- [RFC 2813 - Server Protocol](https://datatracker.ietf.org/doc/html/rfc2813)

[^1]: [RFC 2812 - Client Protocol](https://datatracker.ietf.org/doc/html/rfc2812)
[^2]: [modern IRC documentation](https://modern.ircdocs.horse/)
[^3]: [usable Ports](https://en.wikipedia.org/wiki/Port_(computer_networking))
[^4]: [port number registry](https://www.iana.org/assignments/service-names-port-numbers/service-names-port-numbers.xhtml?&page=5)
[^5]: [irssi - IRC-client](https://irssi.org/)
[^6]: [Transfer files in `irc` with `Irssi`](https://irssi.org/documentation/help/dcc/)
