
# pmail

**Personal IP Mail** — A simple serverless mail system that uses IP addresses instead of phone numbers or centralized mail servers.

`pmail` allows users to send messages directly to another user's IP address over HTTP.

## Features

- Direct IP-to-IP messaging
- No central mail server or user directory
- Local contact management
- Local inbox storage
- Mail history with time filters
- Mail deletion
- Lightweight C++ implementation

## Requirements

- Linux or another POSIX-compatible operating system
- C++17 compiler (GCC or Clang)
- IPv4 network connectivity

## Installation

Clone the repository:

```bash
git clone https://github.com/pipo-amazing/Pmail.git
cd Pmail
```

Run the installer:

```bash
chmod +x install.sh
./install.sh
```

Make sure `~/.local/bin` is in your PATH.


### Windows

> **Note:** Native Windows installation is not supported yet. Use **WSL 2** to run pmail on Windows.

1. Open **PowerShell as Administrator** and install Ubuntu on WSL 2:

```powershell
wsl --install -d Ubuntu
```

2. Restart Windows if requested, then open **Ubuntu** from the Start menu and finish the first-time setup.

3. In the Ubuntu terminal, install the build tools:

```bash
sudo apt update
sudo apt install -y git g++
```

4. Clone and install pmail:

```bash
git clone https://github.com/pipo-amazing/Pmail.git
cd Pmail
chmod +x install.sh
./install.sh
```

5. Verify the installation:

```bash
pmail --version
pmail --help
```

Run all `pmail` commands from the Ubuntu (WSL) terminal, not from Command Prompt or PowerShell.

## Usage

### General

```bash
pmail -v
pmail -h
```

### Contacts

Add a contact:

```bash
pmail -add "192.168.1.10" "friend"
```

List contacts:

```bash
pmail -ls -member
```

Rename a contact:

```bash
pmail -edit "friend" "new-name"
```

### Sending Mail

```bash
pmail "friend" "Hello" "Hello from pmail!"
```

The username is a local alias that resolves to an IP address.

### Inbox

List all mail:

```bash
pmail -ls -inbox
```

List only new mail:

```bash
pmail -ls -inbox -new
```

Filter by time:

```bash
pmail -ls -inbox 30m
pmail -ls -inbox 2h
pmail -ls -inbox 7d
```

Delete mail:

```bash
pmail -del "MAIL_ID"
```

Supported time units:

| Unit | Meaning |
|---|---|
| `s` | Seconds |
| `m` | Minutes |
| `h` | Hours |
| `d` | Days |

### Server

Start the receiving server:

```bash
pmail -run "8765"
```

Stop the server:

```bash
pmail -close
```

The current sender implementation uses port `8765`.

### Notifications

```bash
pmail -noti -on
pmail -noti -off
```

Note: Notification preference storage exists, but full real-time notification delivery is not implemented yet.

## Storage

All data is stored locally:

```text
~/.pmail/
├── contacts.txt
├── inbox/
├── notify
└── server.pid
```

No cloud account or central directory is required.

## Network Notes

`pmail` uses direct IPv4 connections.

For communication over the public internet, the receiving device must be reachable from the sender. Depending on the network, this may require port forwarding.

Networks using CGNAT or restrictive firewalls may prevent direct connections.

The current implementation uses plain HTTP without TLS or message authentication. Do not expose it to untrusted networks for sensitive communication.

## License

Pmail is licensed under the **GNU General Public License v2.0 only (GPL-2.0-only)**. See [LICENSE](LICENSE) for the full license text.

You may use, modify, and redistribute Pmail under the terms of GPL-2.0-only. If you distribute a modified version, you must provide the corresponding source code under the same license. The software is provided without warranty, as permitted by the license.
