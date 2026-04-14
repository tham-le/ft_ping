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
| `-v, --verbose` | Verbose output (show ICMP error details) |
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
