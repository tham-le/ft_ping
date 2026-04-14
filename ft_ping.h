#ifndef FT_PING_H
#define FT_PING_H

#include <stdio.h>
#include <string.h>
#include <arpa/inet.h>
#include <netdb.h>

enum e_flags {
    FLAG_NONE = 0,
    FLAG_VERBOSE = 1 << 0,
};

void ping(char *target, int flag);

#endif
