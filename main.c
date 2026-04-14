#include "ft_ping.h"

void usage() {
    printf("Usage: ft_ping [-dnrvfqR?V] [-t TYPE] [-c NUMBER] [-i NUMBER] [-T NUM] [-w N]\n"
           "[-W N] [-l NUMBER] [-p PATTERN] [-s NUMBER] [--address] [--echo]\n"
           "[--mask] [--timestamp] [--type=TYPE] [--count=NUMBER] [--debug]\n"
           "[--interval=NUMBER] [--numeric] [--ignore-routing] [--ttl=N]\n"
           "[--tos=NUM] [--verbose] [--timeout=N] [--linger=N] [--flood]\n"
           "[--ip-timestamp=FLAG] [--preload=NUMBER] [--pattern=PATTERN]\n"
           "[--quiet] [--route] [--size=NUMBER] [--help] [--usage]\n");
}

void help() {
    printf("Usage: ft_ping [OPTION...] HOST ...\n"
           "Send ICMP ECHO_REQUEST packets to network hosts.\n\n"
           "Options controlling ICMP request type\n"
           "    --address              send ICMP\n"
           "    --echo                 send ICMP\n"
           "    --mask                 same as -\n"
           "    --timestamp            send ICMP\n"
           "-t, --type=TYPE            send TYPE\n\n"
           "Options valid for all request types:\n\n"
           "-c, --count=NUMBER         stop after NUMBER replies\n"
           "-d, --debug                set the socket SO_DEBUG option\n"
           "-i, --interval=NUMBER      wait NUMBER seconds between sending each packet\n"
           "-n, --numeric              do not resolve hostnames\n");

    printf("\nOptions valid for --echo requests:\n\n"
           "-l, --preload=NUMBER       send NUMBER packets before falling into normal mode of behavior (root only)\n"
           "-p, --pattern=PATTERN      fill ICMP packet with given pattern (hex)\n"
           "-q, --quiet                quiet output\n"
           "-R, --route                record route\n"
           "-s, --size=NUMBER          send NUMBER data octets\n\n"
           "-?, --help                 give this help list\n"
           "    --usage                give a short usage message\n"
           "-V, --version              print program version\n");
}

static int parse_int_arg(char *argv[], int i, int argc, const char *name, int *value) {
    if (i + 1 >= argc) {
        fprintf(stderr, "ft_ping: option '%s' requires an argument\n", name);
        return -1;
    }
    *value = atoi(argv[i + 1]);
    return 0;
}

int main(int argc, char *argv[]) {
    char *target = NULL;
    struct s_options opts;
    memset(&opts, 0, sizeof(opts));

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-?") == 0) {
            help();
            return 0;
        } else if (strcmp(argv[i], "--usage") == 0) {
            usage();
            return 0;
        } else if (strcmp(argv[i], "--verbose") == 0 || strcmp(argv[i], "-v") == 0) {
            opts.flags |= FLAG_VERBOSE;
        } else if (strncmp(argv[i], "--ttl=", 6) == 0) {
            opts.ttl = atoi(argv[i] + 6);
        } else if (strcmp(argv[i], "--ttl") == 0) {
            if (parse_int_arg(argv, i, argc, "--ttl", &opts.ttl) < 0)
                return EX_USAGE;
            i++;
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
