#ifndef FT_PING_H
#define FT_PING_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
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
#define MAX_PATTERN_LEN 16
#define MAX_PACKET_SIZE 65536

enum e_flags {
    FLAG_NONE    = 0,
    FLAG_VERBOSE = 1 << 0,
    FLAG_NUMERIC = 1 << 1,
    FLAG_ROUTE   = 1 << 2,
    FLAG_FLOOD   = 1 << 3,
};

enum e_ts_type {
    TS_NONE = 0,
    TS_TSONLY,
    TS_TSADDR,
};

struct s_options {
    int flags;
    int ttl;
    int count;
    int deadline;
    int timeout;
    int data_size;
    int tos;
    int preload;
    unsigned char pattern[MAX_PATTERN_LEN];
    int pattern_len;
    int ip_timestamp;
};

int ping(char *target, struct s_options *opts);
char *parse_arguments(int argc, char *argv[], struct s_options *opts);

#endif
