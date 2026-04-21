#include "ft_ping.h"

static void usage(void) {
    printf("Usage: ft_ping [-nqv?] [-c NUMBER] [-s NUMBER] [--ttl=N]\n"
           "            [--help] [--usage] HOST\n");
    exit(0);
}

static void help(void) {
    printf("Usage: ft_ping [OPTION...] HOST\n"
           "Send ICMP ECHO_REQUEST packets to network hosts.\n\n"
           " Options:\n\n"
           "  -c, --count=NUMBER       stop after sending NUMBER packets\n"
           "  -n, --numeric            do not resolve host addresses\n"
           "  -q, --quiet              quiet output (only summary)\n"
           "      --ttl=N              specify N as time-to-live\n"
           "  -v, --verbose            verbose output\n"
           "  -s, --size=NUMBER        send NUMBER data octets\n\n"
           "  -?, --help               give this help list\n"
           "      --usage              give a short usage message\n");
    exit(0);
}

static int parse_int_arg(char *argv[], int i, int argc, const char *name, int *value) {
    if (i + 1 >= argc) {
        fprintf(stderr, "ft_ping: option '%s' requires an argument\n", name);
        return -1;
    }
    char *endptr;
    long val = strtol(argv[i + 1], &endptr, 10);
    if (*endptr != '\0' || val < 0 || val > INT_MAX) {
        fprintf(stderr, "ft_ping: invalid argument for '%s': %s\n", name, argv[i + 1]);
        return -1;
    }
    *value = (int)val;
    return 0;
}

static int parse_long_opt(const char *arg, const char *prefix, int *value) {
    size_t len = strlen(prefix);
    if (strncmp(arg, prefix, len) == 0 && arg[len] == '=') {
        char *endptr;
        long val = strtol(arg + len + 1, &endptr, 10);
        if (*endptr != '\0' || val < 0 || val > INT_MAX) {
            fprintf(stderr, "ft_ping: invalid value for %s: %s\n", prefix, arg + len + 1);
            return -1;
        }
        *value = (int)val;
        return 1;
    }
    return 0;
}

char *parse_arguments(int argc, char *argv[], struct s_options *opts) {
    char *target = NULL;

    for (int i = 1; i < argc; i++) {
        int ret;

        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-?") == 0) {
            help();
        } else if (strcmp(argv[i], "--usage") == 0) {
            usage();
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            opts->flags |= FLAG_VERBOSE;
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--numeric") == 0) {
            opts->flags |= FLAG_NUMERIC;
        } else if (strcmp(argv[i], "-q") == 0 || strcmp(argv[i], "--quiet") == 0) {
            opts->flags |= FLAG_QUIET;
        } else if (strcmp(argv[i], "--ttl") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->ttl) < 0)
                exit(EX_USAGE);
            i++;
        } else if ((ret = parse_long_opt(argv[i], "--ttl", &opts->ttl)) != 0) {
            if (ret < 0) exit(EX_USAGE);
        } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--count") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->count) < 0)
                exit(EX_USAGE);
            i++;
        } else if ((ret = parse_long_opt(argv[i], "--count", &opts->count)) != 0) {
            if (ret < 0) exit(EX_USAGE);
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--size") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts->data_size) < 0)
                exit(EX_USAGE);
            i++;
        } else if ((ret = parse_long_opt(argv[i], "--size", &opts->data_size)) != 0) {
            if (ret < 0) exit(EX_USAGE);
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