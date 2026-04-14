#include "ft_ping.h"

static void usage(void) {
    printf("Usage: ft_ping [-nrv?] [-c NUMBER] [-s NUMBER] [-T NUM] [-w N] [-W N]\n"
           "            [--ttl=N] [--verbose] [--numeric] [--ignore-routing]\n"
           "            [--count=NUMBER] [--size=NUMBER] [--tos=NUM] [--timeout=N]\n"
           "            [--linger=N] [--help] [--usage] HOST\n");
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

int main(int argc, char *argv[]) {
    char *target = NULL;
    struct s_options opts;
    memset(&opts, 0, sizeof(opts));
    opts.data_size = DEFAULT_DATA_SIZE;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-?") == 0) {
            help();
            return 0;
        } else if (strcmp(argv[i], "--usage") == 0) {
            usage();
            return 0;
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            opts.flags |= FLAG_VERBOSE;
        } else if (strcmp(argv[i], "-n") == 0 || strcmp(argv[i], "--numeric") == 0) {
            opts.flags |= FLAG_NUMERIC;
        } else if (strcmp(argv[i], "-r") == 0 || strcmp(argv[i], "--ignore-routing") == 0) {
            opts.flags |= FLAG_ROUTE;
        } else if (parse_long_opt(argv[i], "--ttl", &opts.ttl)) {
            ;
        } else if (strcmp(argv[i], "--ttl") == 0) {
            if (parse_int_arg(argv, i, argc, "--ttl", &opts.ttl) < 0)
                return EX_USAGE;
            i++;
        } else if (strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--count") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts.count) < 0)
                return EX_USAGE;
            i++;
        } else if (parse_long_opt(argv[i], "--count", &opts.count)) {
            ;
        } else if (strcmp(argv[i], "-w") == 0 || strcmp(argv[i], "--timeout") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts.deadline) < 0)
                return EX_USAGE;
            i++;
        } else if (parse_long_opt(argv[i], "--timeout", &opts.deadline)) {
            ;
        } else if (strcmp(argv[i], "-W") == 0 || strcmp(argv[i], "--linger") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts.timeout) < 0)
                return EX_USAGE;
            i++;
        } else if (parse_long_opt(argv[i], "--linger", &opts.timeout)) {
            ;
        } else if (strcmp(argv[i], "-s") == 0 || strcmp(argv[i], "--size") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts.data_size) < 0)
                return EX_USAGE;
            i++;
        } else if (parse_long_opt(argv[i], "--size", &opts.data_size)) {
            ;
        } else if (strcmp(argv[i], "-T") == 0 || strcmp(argv[i], "--tos") == 0) {
            if (parse_int_arg(argv, i, argc, argv[i], &opts.tos) < 0)
                return EX_USAGE;
            i++;
        } else if (parse_long_opt(argv[i], "--tos", &opts.tos)) {
            ;
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "ft_ping: invalid option -- '%s'\n", argv[i] + 1);
            fprintf(stderr, "Try 'ft_ping --help' or 'ft_ping --usage' for more information.\n");
            return EX_USAGE;
        } else {
            if (target == NULL)
                target = argv[i];
        }
    }
    if (target == NULL) {
        fprintf(stderr, "ft_ping: missing host operand\n");
        fprintf(stderr, "Try 'ft_ping --help' or 'ft_ping --usage' for more information.\n");
        return EX_USAGE;
    }
    return ping(target, &opts);
}
