#ifndef FT_PING_H
#define FT_PING_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <limits.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <sysexits.h>
#include <math.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>

#define DEFAULT_DATA_SIZE 56
#define MAX_PACKET_SIZE 65536
#define PING_INTERVAL_SEC 1
#define SOCKET_TIMEOUT_SEC 1
#define FINAL_WAIT_TIMEOUT_SEC 2

enum e_flags {
    FLAG_NONE    = 0,
    FLAG_VERBOSE = 1 << 0,
    FLAG_NUMERIC = 1 << 1,
    FLAG_QUIET   = 1 << 2,
};

struct s_options {
    int flags;
    int ttl;
    int count;
    int data_size;
};

int ping(char *target, struct s_options *opts);
char *parse_arguments(int argc, char *argv[], struct s_options *opts);

#endif
