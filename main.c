#include "ft_ping.h"

static void usage(void) {
    printf("Usage: ft_ping [-fnrv?] [-c NUMBER] [-l NUMBER] [-p PATTERN] [-s NUMBER]\n"
           "            [-T NUM] [-w N] [-W N] [--ttl=N] [--ip-timestamp=FLAG]\n"
           "            [--help] [--usage] HOST\n");
}

static void help(void) {
    printf("Usage: ft_ping [OPTION...] HOST\n"
           "Send ICMP ECHO_REQUEST packets to network hosts.\n\n"
           " Options valid for all request types:\n\n"
           "  -c, --count=NUMBER       stop after sending NUMBER packets\n"
           "  -n, --numeric            do not resolve host addresses\n"
           "  -r, --ignore-routing     send directly to a host on an attached network\n"
           "      --ttl=N              specify N as time-to-live\n"
           "  -T, --tos=NUM            set type of service (TOS) to NUM\n"
           "  -v, --verbose            verbose output\n"
           "  -w, --timeout=N          stop after N seconds\n"
           "  -W, --linger=N           number of seconds to wait for response\n\n"
           " Options valid for --echo requests:\n\n"
           "  -f, --flood              flood ping (root only)\n"
           "      --ip-timestamp=FLAG  IP timestamp of type FLAG (tsonly or tsaddr)\n"
           "  -l, --preload=NUMBER     send NUMBER packets as fast as possible before\n"
           "                           falling into normal mode of behavior (root only)\n"
           "  -p, --pattern=PATTERN    fill ICMP packet with given pattern (hex)\n"
           "  -s, --size=NUMBER        send NUMBER data octets\n\n"
           "  -?, --help               give this help list\n"
           "      --usage              give a short usage message\n");
}

static int parse_int_arg(char *argv[], int i, int argc, const char *name, int *value) {
    if (i + 1 >= argc) {
        fprintf(stderr, "ft_ping: option '%s' requires an argument\n", name);
        return -1;
    }
    *value = atoi(argv[i + 1]);
    return 0;
}

static int parse_long_opt(const char *arg, const char *prefix, int *value) {
    size_t len = strlen(prefix);
    if (strncmp(arg, prefix, len) == 0 && arg[len] == '=') {
        *value = atoi(arg + len + 1);
        return 1;
    }
    return 0;
}

static int parse_str_arg(char *argv[], int i, int argc, const char *name, char **value) {
    if (i + 1 >= argc) {
        fprintf(stderr, "ft_ping: option '%s' requires an argument\n", name);
        return -1;
    }
    *value = argv[i + 1];
    return 0;
}

static int parse_pattern(const char *str, unsigned char *buf, int max_len) {
    int len = 0;
    while (*str && len < max_len) {
        unsigned int byte;
        if (str[1] == '\0') {
            fprintf(stderr, "ft_ping: error in pattern near %s\n", str);
            return -1;
        }
        if (sscanf(str, "%2x", &byte) != 1) {
            fprintf(stderr, "ft_ping: error in pattern near %s\n", str);
            return -1;
        }
        buf[len++] = (unsigned char)byte;
        str += 2;
    }
    return len;
}

static int parse_ip_timestamp(const char *str) {
    if (strcmp(str, "tsonly") == 0)
        return TS_TSONLY;
    if (strcmp(str, "tsaddr") == 0)
        return TS_TSADDR;
    fprintf(stderr, "ft_ping: invalid timestamp type: '%s'\n", str);
    return -1;
}

static char *parse_arguments(int argc, char *argv[], struct s_options *opts) {
    char *target = NULL;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-?") == 0) {
            help();
            exit(0);
        } else if (strcmp(argv[i], "--usage") == 0) {
            usage();
            exit(0);
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            opts->flags |= FLAG_VERBOSE;
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--numeric") == 0) {
            opts->flags |= FLAG_NUMERIC;
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--ignore-routing") == 0) {
            opts->flags |= FLAG_ROUTE;
        } else if (strcmp(argv[i], "-f") == 0 || strcmp(argv[i], "--flood") == 0) {
            opts->flags |= FLAG_FLOOD;
        } else if (parse_long_opt(argv[i], "--ttl", &opts->ttl)) {
            continue;
        } else if (strcmp(argv[i], "--ttl") == 0) {
            if (parse_int_arg(argv, i, argc, "--ttl", &opts->ttl) < 0)
                exit(EX_USAGE);
            i++;
        } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--count") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->count) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--count", &opts->count)) {
            continue;
        } else if (strcmp(argv[i], "-w") == 0 || strcmp(argv[i], "--timeout") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->deadline) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--timeout", &opts->deadline)) {
            continue;
        } else if (strcmp(argv[i], "-W") == 0 || strcmp(argv[i], "--linger") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->timeout) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--linger", &opts->timeout)) {
            continue;
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--size") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->data_size) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--size", &opts->data_size)) {
            continue;
        } else if (strcmp(argv[i], "-T") == 0 || strcmp(argv[i], "--tos") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->tos) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--tos", &opts->tos)) {
            continue;
        } else if (strcmp(argv[i], "-l") == 0 || strcmp(argv[i], "--preload") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->preload) < 0)
                exit(EX_USAGE);
            i++;
        } else if (parse_long_opt(argv[i], "--preload", &opts->preload)) {
            continue;
        } else if (strcmp(argv[i], "-p") == 0 || strcmp(argv[i], "--pattern") == 0) {
            char *pat_str;
            if (parse_str_arg(argv, i, argc, argv[i], &pat_str) < 0)
                exit(EX_USAGE);
            opts->pattern_len = parse_pattern(pat_str, opts->pattern, MAX_PATTERN_LEN);
            if (opts->pattern_len < 0)
                exit(EX_USAGE);
            i++;
        } else if (strncmp(argv[i], "--ip-timestamp=", sizeof("--ip-timestamp=") - 1) == 0) {
            opts->ip_timestamp = parse_ip_timestamp(argv[i] + sizeof("--ip-timestamp=") - 1);
            if (opts->ip_timestamp < 0)
                exit(EX_USAGE);
        } else if (strcmp(argv[i], "--ip-timestamp") == 0) {
            char *ts_str;
            if (parse_str_arg(argv, i, argc, "--ip-timestamp", &ts_str) < 0)
                exit(EX_USAGE);
            opts->ip_timestamp = parse_ip_timestamp(ts_str);
            if (opts->ip_timestamp < 0)
                exit(EX_USAGE);
            i++;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "ft_ping: invalid option -- '%s'\n", argv[i] + 1);
            fprintf(stderr, "Try 'ft_ping --help' or 'ft_ping --usage' for more information.\n");
            exit(EX_USAGE);
        } else {
            if (target == NULL)
                target = argv[i];
        }
    }

    if (target == NULL) {
        fprintf(stderr, "ft_ping: missing host operand\n");
        fprintf(stderr, "Try 'ft_ping --help' or 'ft_ping --usage' for more information.\n");
        exit(EX_USAGE);
    }

    return target;
}

int main(int argc, char *argv[]) {
    struct s_options opts;
    memset(&opts, 0, sizeof(opts));
    opts.data_size = DEFAULT_DATA_SIZE;

    char *target = parse_arguments(argc, argv, &opts);
    return ping(target, &opts);
}
