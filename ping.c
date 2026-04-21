#include "ft_ping.h"

struct s_stats {
    int sent;
    int received;
    double min;
    double max;
    double sum;
    double sum_sq;
    char *target;
};

static struct {
    volatile int running;
    volatile int send_now;
    uint16_t ping_id;
    struct s_stats stats;
} g_ping_state = {1, 1, 0, {0}};

static void sigint_handler(int sig) {
    (void)sig;
    g_ping_state.running = 0;
}

static void sigalrm_handler(int sig) {
    (void)sig;
    g_ping_state.send_now = 1;
}

static unsigned short checksum(void *data, int len) {
    unsigned short *buf = data;
    unsigned long sum = 0;

    while (len > 1) {
        sum += *buf++;
        len -= 2;
    }
    if (len == 1)
        sum += *(unsigned char *)buf;
    sum = (sum >> 16) + (sum & 0xFFFF);
    sum += (sum >> 16);
    return (unsigned short)(~sum);
}

static double time_diff_ms(struct timeval *start, struct timeval *end) {
    return (end->tv_sec - start->tv_sec) * 1000.0 +
           (end->tv_usec - start->tv_usec) / 1000.0;
}

static void print_stats(void) {
    printf("\n--- %s ping statistics ---\n", g_ping_state.stats.target);
    int loss = 0;
    if (g_ping_state.stats.sent > 0)
        loss = (int)(((g_ping_state.stats.sent - g_ping_state.stats.received) * 100) / g_ping_state.stats.sent);
    printf("%d packets transmitted, %d packets received, %d%% packet loss\n",
           g_ping_state.stats.sent, g_ping_state.stats.received, loss);
    if (g_ping_state.stats.received > 0) {
        double avg = g_ping_state.stats.sum / g_ping_state.stats.received;
        double var = (g_ping_state.stats.sum_sq / g_ping_state.stats.received) - (avg * avg);
        double stddev = sqrt(var < 0 ? 0 : var);
        printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n",
               g_ping_state.stats.min, avg, g_ping_state.stats.max, stddev);
    }
}

static void update_stats(double rtt) {
    int is_first = (g_ping_state.stats.received == 0);

    g_ping_state.stats.received++;
    g_ping_state.stats.sum += rtt;
    g_ping_state.stats.sum_sq += rtt * rtt;
    if (is_first || rtt < g_ping_state.stats.min)
        g_ping_state.stats.min = rtt;
    if (rtt > g_ping_state.stats.max)
        g_ping_state.stats.max = rtt;
}

static const char *icmp_error_str(int type, int code) {
    if (type == ICMP_DEST_UNREACH) {
        switch (code) {
        case ICMP_NET_UNREACH:  return "Destination Net Unreachable";
        case ICMP_HOST_UNREACH: return "Destination Host Unreachable";
        case ICMP_PROT_UNREACH: return "Destination Protocol Unreachable";
        case ICMP_PORT_UNREACH: return "Destination Port Unreachable";
        case ICMP_FRAG_NEEDED:  return "Fragmentation needed and DF set";
        case ICMP_SR_FAILED:    return "Source Route Failed";
        default:                return "Destination Unreachable";
        }
    }
    if (type == ICMP_TIME_EXCEEDED)
        return "Time to live exceeded";
    if (type == ICMP_REDIRECT)
        return "Redirect";
    if (type == ICMP_SOURCE_QUENCH)
        return "Source Quench";
    return "Unknown ICMP error";
}

static void print_ip_header(struct iphdr *ip) {
    unsigned char *p = (unsigned char *)ip;
    int len = ip->ihl * 4;

    printf("IP Hdr Dump:\n ");
    for (int i = 0; i < len; i++) {
        printf("%02x", p[i]);
        if (i % 2 == 1 && i < len - 1)
            printf(" ");
    }
    printf(" \n");

    char src[INET_ADDRSTRLEN], dst[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &ip->saddr, src, sizeof(src));
    inet_ntop(AF_INET, &ip->daddr, dst, sizeof(dst));

    printf("Vr HL TOS  Len   ID Flg  off TTL Pro  cks      Src\tDst\tData\n");
    printf(" %1x  %1x  %02x %04x %04x   %1x %04x  %02x  %02x %04x %s  %s \n",
           ip->version, ip->ihl, ip->tos,
           ntohs(ip->tot_len), ntohs(ip->id),
           (ntohs(ip->frag_off) >> 13) & 0x7,
           ntohs(ip->frag_off) & 0x1FFF,
           ip->ttl, ip->protocol,
           ntohs(ip->check), src, dst);
}


static void send_ping(int sockfd, struct sockaddr_in *addr, int seq,
                      int packet_size) {
    char packet[MAX_PACKET_SIZE];
    if (packet_size > MAX_PACKET_SIZE)
        packet_size = MAX_PACKET_SIZE;
    memset(packet, 0, packet_size);

    struct icmphdr *icmp = (struct icmphdr *)packet;
    icmp->type = ICMP_ECHO;
    icmp->code = 0;
    icmp->un.echo.id = htons(g_ping_state.ping_id);
    icmp->un.echo.sequence = htons(seq);

    char *payload = packet + sizeof(struct icmphdr);
    int payload_len = packet_size - (int)sizeof(struct icmphdr);

    if (payload_len >= (int)sizeof(struct timeval)) {
        struct timeval *tp = (struct timeval *)payload;
        gettimeofday(tp, NULL);
    }

    icmp->checksum = 0;
    icmp->checksum = checksum(packet, packet_size);

    if (sendto(sockfd, packet, packet_size, 0,
               (struct sockaddr *)addr, sizeof(*addr)) < 0) {
        perror("sendto");
    }
    g_ping_state.stats.sent++;
}


static int is_error_type(int type) {
    return type == ICMP_DEST_UNREACH ||
           type == ICMP_TIME_EXCEEDED ||
           type == ICMP_REDIRECT ||
           type == ICMP_SOURCE_QUENCH;
}

static void handle_echo_reply(char *recv_buf, ssize_t bytes,
                              struct iphdr *ip_hdr, struct icmphdr *reply,
                              struct timeval *recv_time,
                              const char *ip, struct s_options *opts) {
    int ip_header_len = ip_hdr->ihl * 4;
    int icmp_payload = bytes - ip_header_len - (int)sizeof(struct icmphdr);
    int has_rtt = icmp_payload >= (int)sizeof(struct timeval);
    double rtt = 0;

    if (has_rtt) {
        struct timeval *send_time = (struct timeval *)(recv_buf + ip_header_len +
                                                       sizeof(struct icmphdr));
        rtt = time_diff_ms(send_time, recv_time);
    }
    update_stats(rtt);

    if (opts->flags & FLAG_QUIET)
        return;

    if (has_rtt) {
        printf("%ld bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\n",
               bytes - ip_header_len, ip,
               ntohs(reply->un.echo.sequence),
               ip_hdr->ttl, rtt);
    } else {
        printf("%ld bytes from %s: icmp_seq=%d ttl=%d\n",
               bytes - ip_header_len, ip,
               ntohs(reply->un.echo.sequence),
               ip_hdr->ttl);
    }
}

static void handle_icmp_error(ssize_t bytes, int ip_header_len,
                              struct icmphdr *reply,
                              struct sockaddr_in *recv_addr,
                              struct s_options *opts) {
    struct iphdr *orig_ip = (struct iphdr *)((char *)reply + sizeof(struct icmphdr));
    struct icmphdr *orig_icmp = (struct icmphdr *)((char *)orig_ip + (orig_ip->ihl * 4));

    if (orig_icmp->un.echo.id != htons(g_ping_state.ping_id))
        return;

    char from_ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &recv_addr->sin_addr, from_ip, sizeof(from_ip));

    printf("%ld bytes from %s: %s\n",
           bytes - ip_header_len, from_ip,
           icmp_error_str(reply->type, reply->code));

    if (opts->flags & FLAG_VERBOSE) {
        print_ip_header(orig_ip);
        printf("ICMP: type %d, code %d, size %d, id 0x%04x, seq 0x%04x\n",
               orig_icmp->type, orig_icmp->code,
               ntohs(orig_ip->tot_len) - (int)(orig_ip->ihl * 4),
               ntohs(orig_icmp->un.echo.id),
               ntohs(orig_icmp->un.echo.sequence));
    }
}

static void recv_ping(int sockfd, const char *ip, struct s_options *opts) {
    char recv_buf[MAX_PACKET_SIZE];
    struct sockaddr_in recv_addr;
    socklen_t addr_len = sizeof(recv_addr);
    struct timeval recv_time;

    ssize_t bytes = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                             (struct sockaddr *)&recv_addr, &addr_len);
    if (bytes < 0) {
        if (errno == EINTR || errno == EAGAIN)
            return;
        perror("recvfrom");
        return;
    }

    gettimeofday(&recv_time, NULL);

    struct iphdr *ip_hdr = (struct iphdr *)recv_buf;
    int ip_header_len = ip_hdr->ihl * 4;
    struct icmphdr *reply = (struct icmphdr *)(recv_buf + ip_header_len);

    if (reply->type == ICMP_ECHOREPLY &&
        reply->un.echo.id == htons(g_ping_state.ping_id))
        handle_echo_reply(recv_buf, bytes, ip_hdr, reply, &recv_time, ip, opts);
    else if (is_error_type(reply->type))
        handle_icmp_error(bytes, ip_header_len, reply, &recv_addr, opts);
}

static int should_stop_loop(struct s_options *opts, struct timeval *last_send_time) {
    if (opts->count <= 0 || g_ping_state.stats.sent < opts->count)
        return 0;

    if (g_ping_state.stats.received >= g_ping_state.stats.sent)
        return 1;

    struct timeval now;
    gettimeofday(&now, NULL);
    return (now.tv_sec - last_send_time->tv_sec >= FINAL_WAIT_TIMEOUT_SEC);
}

static void ping_loop(int sockfd, struct sockaddr_in *dest_addr,
                       const char *ip, int packet_size, struct s_options *opts) {
    int seq = 0;
    struct timeval last_send_time;

    gettimeofday(&last_send_time, NULL);

    while (g_ping_state.running) {
        int count_reached = (opts->count > 0 && g_ping_state.stats.sent >= opts->count);

        if (g_ping_state.send_now && !count_reached) {
            g_ping_state.send_now = 0;
            send_ping(sockfd, dest_addr, seq++, packet_size);
            gettimeofday(&last_send_time, NULL);
            alarm(PING_INTERVAL_SEC);
        }
        recv_ping(sockfd, ip, opts);
        if (should_stop_loop(opts, &last_send_time))
            break;
    }
}

static int resolve_target(const char *target, struct sockaddr_in *dest_addr) {
    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_RAW;
    hints.ai_protocol = IPPROTO_ICMP;

    int ret = getaddrinfo(target, NULL, &hints, &res);
    if (ret != 0) {
        fprintf(stderr, "ft_ping: unknown host\n");
        return -1;
    }

    *dest_addr = *(struct sockaddr_in *)res->ai_addr;
    freeaddrinfo(res);
    return 0;
}

static int create_icmp_socket(void) {
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        perror("socket");
        return -1;
    }
    return sockfd;
}

static int setup_socket_timeout(int sockfd) {
    struct timeval tv;
    tv.tv_sec = SOCKET_TIMEOUT_SEC;
    tv.tv_usec = 0;
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt SO_RCVTIMEO");
        return -1;
    }
    return 0;
}

static int setup_socket_ttl(int sockfd, int ttl) {
    if (ttl > 0) {
        if (setsockopt(sockfd, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl)) < 0) {
            perror("setsockopt TTL");
            return -1;
        }
    }
    return 0;
}

static int setup_socket(int sockfd, struct s_options *opts) {
    if (setup_socket_ttl(sockfd, opts->ttl) < 0)
        return -1;
    if (setup_socket_timeout(sockfd) < 0)
        return -1;
    return 0;
}

static void setup_signal_handlers(void) {
    struct sigaction sa;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = sigint_handler;
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = sigalrm_handler;
    sigaction(SIGALRM, &sa, NULL);
}

static void initialize_ping_state(char *target) {
    memset(&g_ping_state.stats, 0, sizeof(g_ping_state.stats));
    g_ping_state.stats.target = target;
    g_ping_state.ping_id = (uint16_t)(getpid() & 0xFFFF);
}

static void print_ping_header(const char *target, const char *ip,
                             struct s_options *opts) {
    if (opts->flags & FLAG_VERBOSE)
        printf("PING %s (%s): %d data bytes, id 0x%04x = %d\n",
               target, ip, opts->data_size,
               g_ping_state.ping_id, g_ping_state.ping_id);
    else
        printf("PING %s (%s): %d data bytes\n", target, ip, opts->data_size);
}

int ping(char *target, struct s_options *opts) {
    struct sockaddr_in dest_addr;

    if (resolve_target(target, &dest_addr) < 0)
        return 1;

    int sockfd = create_icmp_socket();
    if (sockfd < 0)
        return 1;

    if (setup_socket(sockfd, opts) < 0) {
        close(sockfd);
        return 1;
    }

    int packet_size = opts->data_size + (int)sizeof(struct icmphdr);
    if (packet_size > MAX_PACKET_SIZE)
        packet_size = MAX_PACKET_SIZE;

    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &dest_addr.sin_addr, ip, INET_ADDRSTRLEN);

    initialize_ping_state(target);
    print_ping_header(target, ip, opts);
    setup_signal_handlers();

    ping_loop(sockfd, &dest_addr, ip, packet_size, opts);

    print_stats();
    close(sockfd);
    return g_ping_state.stats.received > 0 ? 0 : 1;
}
