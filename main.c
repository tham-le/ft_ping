#include "ft_ping.h"

int main(int argc, char *argv[]) {
    struct s_options opts;
    memset(&opts, 0, sizeof(opts));
    opts.data_size = DEFAULT_DATA_SIZE;

    char *target = parse_arguments(argc, argv, &opts);
    return ping(target, &opts);
}
