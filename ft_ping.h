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

#define PING_DATA_SIZE 56
#define PACKET_SIZE (PING_DATA_SIZE + sizeof(struct icmphdr))

unsigned short checksum(void *data, int len);

enum e_flags {
    FLAG_NONE = 0,
    FLAG_VERBOSE = 1 << 0,
};

struct s_options {
    int flags;
    int ttl;
};

int ping(char *target, struct s_options *opts);

#endif
