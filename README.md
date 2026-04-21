# ft_ping

A reimplementation of the `ping` command in C, following the inetutils-2.0 reference.

## Build

```bash
make        # build
make clean  # remove object files
make fclean # remove object files and binary
make re     # full rebuild
```

## Usage

```bash
sudo ./ft_ping [options] <destination>
```

Requires root privileges (raw ICMP sockets).

## Options

| Flag | Description |
|------|-------------|
| `-v, --verbose` | Verbose output: show process ID in header, detailed ICMP error information |
| `-?, --help` | Show help |
| `--usage` | Show short usage |
| `-c N, --count=N` | Stop after N received replies |
| `-w N, --timeout=N` | Stop after N seconds |
| `-W N, --linger=N` | Set reply wait timeout to N seconds |
| `-s N, --size=N` | Set ICMP payload size (default: 56) |
| `--ttl=N` | Set IP Time To Live |
| `-T N, --tos=N` | Set Type of Service |
| `-n, --numeric` | Numeric output only |
| `-r, --ignore-routing` | Bypass routing table |

## Examples

```bash
sudo ./ft_ping 127.0.0.1
sudo ./ft_ping -c 5 google.com
sudo ./ft_ping -v --ttl 1 google.com
sudo ./ft_ping -s 100 -w 10 8.8.8.8
```

## Tests

```bash
sudo bash test.sh        # main test suite
sudo bash test_edge.sh   # edge case tests
```

## Verbose Flag Behavior

The `--verbose` flag provides additional debugging information:

**1. Header Enhancement:**
- Shows process ID in ping header
```bash
# Normal: PING google.com (142.251.39.206): 56 data bytes
# Verbose: PING google.com (142.251.39.206): 56 data bytes, id 0x5340 = 21312
```

**2. ICMP Error Details:**
- IP header hex dump
- Parsed IP header fields
- ICMP packet details (type, code, size, id, sequence)

**Most useful with network debugging:**
```bash
sudo ./ft_ping -v --ttl=1 google.com    # Shows "Time to live exceeded" details
sudo ./ft_ping -v 192.168.99.99         # Shows "Destination Unreachable" details
```

**Example verbose error output:**
```
92 bytes from edge (10.0.12.1): Time to live exceeded
IP Hdr Dump:
 4500 0054 61d1 4000 0101 3e10 0a00 0ca1 acd9 164e 
Vr HL TOS  Len   ID Flg  off TTL Pro  cks      Src	Dst	Data
 4  5  00 0054 61d1   2 0000  01  01 3e10 10.0.12.161  172.217.22.78 
ICMP: type 8, code 0, size 64, id 0x49b8, seq 0x0000
```
