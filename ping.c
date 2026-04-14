#include "ft_ping.h"

static volatile int g_running = 1;
static volatile int g_send_now = 1;

struct s_stats {
    int sent;
    int received;
    double min;
    double max;
    double sum;
    double sum_sq;
    char *target;
};

static struct s_stats g_stats;

static void sigint_handler(int sig) {
    (void)sig;
    g_running = 0;
}

static void sigalrm_handler(int sig) {
    (void)sig;
    g_send_now = 1;
}

unsigned short checksum(void *data, int len) {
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
    printf("\n--- %s ping statistics ---\n", g_stats.target);
    int loss = 0;
    if (g_stats.sent > 0)
        loss = (int)(((g_stats.sent - g_stats.received) * 100) / g_stats.sent);
    printf("%d packets transmitted, %d packets received, %d%% packet loss\n",
           g_stats.sent, g_stats.received, loss);
    if (g_stats.received > 0) {
        double avg = g_stats.sum / g_stats.received;
        double var = (g_stats.sum_sq / g_stats.received) - (avg * avg);
        double stddev = sqrt(var < 0 ? 0 : var);
        printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n",
               g_stats.min, avg, g_stats.max, stddev);
    }
}

static void update_stats(double rtt) {
    g_stats.received++;
    g_stats.sum += rtt;
    g_stats.sum_sq += rtt * rtt;
    if (rtt < g_stats.min || g_stats.received == 1)
        g_stats.min = rtt;
    if (rtt > g_stats.max)
        g_stats.max = rtt;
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

static void send_ping(int sockfd, struct sockaddr_in *addr, int seq, int packet_size) {
    char packet[packet_size];
    memset(packet, 0, packet_size);

    struct icmphdr *icmp = (struct icmphdr *)packet;
    icmp->type = ICMP_ECHO;
    icmp->code = 0;
    icmp->un.echo.id = htons(getpid() & 0xFFFF);
    icmp->un.echo.sequence = htons(seq);

    struct timeval *tp = (struct timeval *)(packet + sizeof(struct icmphdr));
    gettimeofday(tp, NULL);

    icmp->checksum = 0;
    icmp->checksum = checksum(packet, packet_size);

    if (sendto(sockfd, packet, packet_size, 0,
               (struct sockaddr *)addr, sizeof(*addr)) < 0) {
        perror("sendto");
    }
    g_stats.sent++;
}

static void recv_ping(int sockfd, char *ip, struct s_options *opts) {
    char recv_buf[65536];
    struct sockaddr_in recv_addr;
    socklen_t addr_len = sizeof(recv_addr);
    struct timeval recv_time;

    ssize_t bytes = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                             (struct sockaddr *)&recv_addr, &addr_len);
    if (bytes < 0) {
        if (errno == EINTR)
            return;
        perror("recvfrom");
        return;
    }

    gettimeofday(&recv_time, NULL);

    struct iphdr *ip_hdr = (struct iphdr *)recv_buf;
    int ip_header_len = ip_hdr->ihl * 4;
    struct icmphdr *reply = (struct icmphdr *)(recv_buf + ip_header_len);

    if (reply->type == ICMP_ECHOREPLY &&
        reply->un.echo.id == htons(getpid() & 0xFFFF)) {
        struct timeval *send_time = (struct timeval *)(recv_buf + ip_header_len +
                                                       sizeof(struct icmphdr));
        double rtt = time_diff_ms(send_time, &recv_time);
        update_stats(rtt);

        printf("%ld bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\n",
               bytes - ip_header_len, ip,
               ntohs(reply->un.echo.sequence),
               ip_hdr->ttl, rtt);
    } else if (reply->type == ICMP_DEST_UNREACH ||
               reply->type == ICMP_TIME_EXCEEDED ||
               reply->type == ICMP_REDIRECT ||
               reply->type == ICMP_SOURCE_QUENCH) {
        struct iphdr *orig_ip = (struct iphdr *)((char *)reply + sizeof(struct icmphdr));
        struct icmphdr *orig_icmp = (struct icmphdr *)((char *)orig_ip + (orig_ip->ihl * 4));

        if (orig_icmp->un.echo.id == htons(getpid() & 0xFFFF)) {
            char from_ip[INET_ADDRSTRLEN];
            inet_ntop(AF_INET, &recv_addr.sin_addr, from_ip, sizeof(from_ip));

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
    }
}

static int setup_socket(int sockfd, struct s_options *opts) {
    if (opts->ttl > 0) {
        if (setsockopt(sockfd, IPPROTO_IP, IP_TTL, &opts->ttl, sizeof(opts->ttl)) < 0) {
            perror("setsockopt TTL");
            return -1;
        }
    }
    if (opts->tos > 0) {
        if (setsockopt(sockfd, IPPROTO_IP, IP_TOS, &opts->tos, sizeof(opts->tos)) < 0) {
            perror("setsockopt TOS");
            return -1;
        }
    }
    if (opts->flags & FLAG_ROUTE) {
        int on = 1;
        if (setsockopt(sockfd, SOL_SOCKET, SO_DONTROUTE, &on, sizeof(on)) < 0) {
            perror("setsockopt SO_DONTROUTE");
            return -1;
        }
    }
    if (opts->timeout > 0) {
        struct timeval tv;
        tv.tv_sec = opts->timeout;
        tv.tv_usec = 0;
        if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
            perror("setsockopt SO_RCVTIMEO");
            return -1;
        }
    }
    return 0;
}

int ping(char *target, struct s_options *opts) {
    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_RAW;
    hints.ai_protocol = IPPROTO_ICMP;

    int ret = getaddrinfo(target, NULL, &hints, &res);
    if (ret != 0) {
        fprintf(stderr, "ft_ping: unknown host\n");
        return 1;
    }

    struct sockaddr_in *addr = (struct sockaddr_in *)res->ai_addr;
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        perror("socket");
        freeaddrinfo(res);
        return 1;
    }

    if (setup_socket(sockfd, opts) < 0) {
        close(sockfd);
        freeaddrinfo(res);
        return 1;
    }

    int packet_size = opts->data_size + (int)sizeof(struct icmphdr);
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr->sin_addr, ip, INET_ADDRSTRLEN);

    if (opts->flags & FLAG_VERBOSE)
        printf("PING %s (%s): %d data bytes, id 0x%04x = %d\n",
               target, ip, opts->data_size,
               getpid() & 0xFFFF, getpid() & 0xFFFF);
    else
        printf("PING %s (%s): %d data bytes\n", target, ip, opts->data_size);

    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.target = target;

    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = sigalrm_handler;
    sigaction(SIGALRM, &sa, NULL);

    struct timeval start_time;
    gettimeofday(&start_time, NULL);

    int seq = 0;
    while (g_running) {
        if (g_send_now) {
            g_send_now = 0;
            send_ping(sockfd, addr, seq++, packet_size);
            alarm(1);
        }
        if (opts->count > 0 && g_stats.received >= opts->count) {
            g_running = 0;
            break;
        }
        if (opts->deadline > 0) {
            struct timeval now;
            gettimeofday(&now, NULL);
            if (now.tv_sec - start_time.tv_sec >= opts->deadline) {
                g_running = 0;
                break;
            }
        }
        recv_ping(sockfd, ip, opts);
    }

    print_stats();
    close(sockfd);
    freeaddrinfo(res);
    return g_stats.received > 0 ? 0 : 1;
}
