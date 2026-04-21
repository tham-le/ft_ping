#include "ft_ping.h"

#define IP_OPT_TIMESTAMP      0x44
#define IP_OPT_TIMESTAMP_ADDR 0x48
#define IP_TIMESTAMP_OPT_LEN  40
#define IP_TIMESTAMP_OPT_PTR  5

static volatile int g_running = 1;
static volatile int g_send_now = 1;
static uint16_t g_ping_id = 0;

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
    int is_first = (g_stats.received == 0);

    g_stats.received++;
    g_stats.sum += rtt;
    g_stats.sum_sq += rtt * rtt;
    if (is_first || rtt < g_stats.min)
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

static void fill_pattern(char *payload, int payload_len, struct s_options *opts) {
    if (opts->pattern_len <= 0)
        return;
    for (int i = 0; i < payload_len; i++)
        payload[i] = opts->pattern[i % opts->pattern_len];
}

static void send_ping(int sockfd, struct sockaddr_in *addr, int seq,
                      int packet_size, struct s_options *opts) {
    char packet[MAX_PACKET_SIZE];
    if (packet_size > MAX_PACKET_SIZE)
        packet_size = MAX_PACKET_SIZE;
    memset(packet, 0, packet_size);

    struct icmphdr *icmp = (struct icmphdr *)packet;
    icmp->type = ICMP_ECHO;
    icmp->code = 0;
    icmp->un.echo.id = htons(g_ping_id);
    icmp->un.echo.sequence = htons(seq);

    char *payload = packet + sizeof(struct icmphdr);
    int payload_len = packet_size - (int)sizeof(struct icmphdr);

    if (payload_len >= (int)sizeof(struct timeval)) {
        struct timeval *tp = (struct timeval *)payload;
        gettimeofday(tp, NULL);
    }

    if (opts->pattern_len > 0 && payload_len > (int)sizeof(struct timeval))
        fill_pattern(payload + sizeof(struct timeval),
                     payload_len - (int)sizeof(struct timeval), opts);

    icmp->checksum = 0;
    icmp->checksum = checksum(packet, packet_size);

    if (sendto(sockfd, packet, packet_size, 0,
               (struct sockaddr *)addr, sizeof(*addr)) < 0) {
        perror("sendto");
    }
    g_stats.sent++;

    if (opts->flags & FLAG_FLOOD) {
        putchar('.');
        fflush(stdout);
    }
}

static void print_ip_timestamps(char *recv_buf, struct iphdr *ip_hdr) {
    int ip_header_len = ip_hdr->ihl * 4;
    if (ip_header_len <= 20)
        return;

    unsigned char *opt = (unsigned char *)recv_buf + 20;
    int opt_len = ip_header_len - 20;
    int i = 0;

    while (i < opt_len) {
        if (opt[i] == 0 || opt[i] == 1) {
            i++;
            continue;
        }
        if (i + 3 >= opt_len)
            break;
        if (opt[i] == 0x44 || opt[i] == 0x48) {
            int len = opt[i + 1];
            int ptr = opt[i + 2];
            int flag = opt[i + 3] & 0x0F;
            int offset = 4;

            printf("TS:");
            while (offset + 4 <= len && offset < ptr - 1) {
                if (flag == 1 || flag == 3) {
                    struct in_addr ts_addr;
                    memcpy(&ts_addr, &opt[i + offset], 4);
                    char addr_str[INET_ADDRSTRLEN];
                    inet_ntop(AF_INET, &ts_addr, addr_str, sizeof(addr_str));
                    printf("\t%s\n", addr_str);
                    offset += 4;
                }
                if (offset + 4 <= len && offset < ptr - 1) {
                    uint32_t ts;
                    memcpy(&ts, &opt[i + offset], 4);
                    ts = ntohl(ts);
                    printf("\t%u ms\n", ts);
                    offset += 4;
                }
            }
            break;
        }
        if (i + 1 < opt_len && opt[i + 1] > 0)
            i += opt[i + 1];
        else
            break;
    }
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

    if (opts->flags & FLAG_FLOOD) {
        putchar('\b');
        fflush(stdout);
    } else if (has_rtt) {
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

    if (opts->ip_timestamp != TS_NONE)
        print_ip_timestamps(recv_buf, ip_hdr);
}

static void handle_icmp_error(ssize_t bytes, int ip_header_len,
                              struct icmphdr *reply,
                              struct sockaddr_in *recv_addr,
                              struct s_options *opts) {
    struct iphdr *orig_ip = (struct iphdr *)((char *)reply + sizeof(struct icmphdr));
    struct icmphdr *orig_icmp = (struct icmphdr *)((char *)orig_ip + (orig_ip->ihl * 4));

    if (orig_icmp->un.echo.id != htons(g_ping_id))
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
        reply->un.echo.id == htons(g_ping_id))
        handle_echo_reply(recv_buf, bytes, ip_hdr, reply, &recv_time, ip, opts);
    else if (is_error_type(reply->type))
        handle_icmp_error(bytes, ip_header_len, reply, &recv_addr, opts);
}

static void ping_loop(int sockfd, struct sockaddr_in *dest_addr,
                       const char *ip, int packet_size, struct s_options *opts) {
    int seq = 0;
    struct timeval start_time, last_send_time;
    int reply_wait_secs = opts->timeout > 0 ? opts->timeout : 2;

    for (int i = 0; i < opts->preload && g_running; i++)
        send_ping(sockfd, dest_addr, seq++, packet_size, opts);

    gettimeofday(&start_time, NULL);
    last_send_time = start_time;

    while (g_running) {
        int count_reached = (opts->count > 0 && g_stats.sent >= opts->count);

        if (g_send_now && !count_reached) {
            g_send_now = 0;
            send_ping(sockfd, dest_addr, seq++, packet_size, opts);
            gettimeofday(&last_send_time, NULL);
            if (opts->flags & FLAG_FLOOD)
                alarm(0);
            else
                alarm(1);
        }
        if (opts->deadline > 0) {
            struct timeval now;
            gettimeofday(&now, NULL);
            if (now.tv_sec - start_time.tv_sec >= opts->deadline)
                break;
        }
        recv_ping(sockfd, ip, opts);
        if (count_reached) {
            if (g_stats.received >= g_stats.sent)
                break;
            struct timeval now;
            gettimeofday(&now, NULL);
            if (now.tv_sec - last_send_time.tv_sec >= reply_wait_secs)
                break;
        }
        if (opts->flags & FLAG_FLOOD)
            g_send_now = 1;
    }
}

static int setup_socket(int sockfd, struct s_options *opts) {
    struct timeval tv;
    int on = 1;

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
        if (setsockopt(sockfd, SOL_SOCKET, SO_DONTROUTE, &on, sizeof(on)) < 0) {
            perror("setsockopt SO_DONTROUTE");
            return -1;
        }
    }
    tv.tv_sec = opts->timeout > 0 ? opts->timeout : 1;
    tv.tv_usec = 0;
    if (setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt SO_RCVTIMEO");
        return -1;
    }
    if (opts->ip_timestamp != TS_NONE) {
        unsigned char ts_opt[44];
        memset(ts_opt, 0, sizeof(ts_opt));
        ts_opt[0] = (opts->ip_timestamp == TS_TSADDR) ? IP_OPT_TIMESTAMP_ADDR : IP_OPT_TIMESTAMP;
        ts_opt[1] = IP_TIMESTAMP_OPT_LEN;
        ts_opt[2] = IP_TIMESTAMP_OPT_PTR;
        ts_opt[3] = (opts->ip_timestamp == TS_TSADDR) ? 1 : 0;
        if (setsockopt(sockfd, IPPROTO_IP, IP_OPTIONS, ts_opt, ts_opt[1]) < 0) {
            perror("setsockopt IP_OPTIONS");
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

    struct sockaddr_in dest_addr = *(struct sockaddr_in *)res->ai_addr;
    freeaddrinfo(res);

    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        perror("socket");
        return 1;
    }

    if (setup_socket(sockfd, opts) < 0) {
        close(sockfd);
        return 1;
    }

    int packet_size = opts->data_size + (int)sizeof(struct icmphdr);
    if (packet_size > MAX_PACKET_SIZE)
        packet_size = MAX_PACKET_SIZE;

    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &dest_addr.sin_addr, ip, INET_ADDRSTRLEN);

    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.target = target;
    g_ping_id = (uint16_t)(getpid() & 0xFFFF);

    if (opts->flags & FLAG_VERBOSE)
        printf("PING %s (%s): %d data bytes, id 0x%04x = %d\n",
               target, ip, opts->data_size,
               g_ping_id, g_ping_id);
    else
        printf("PING %s (%s): %d data bytes\n", target, ip, opts->data_size);

    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = sigalrm_handler;
    sigaction(SIGALRM, &sa, NULL);

    ping_loop(sockfd, &dest_addr, ip, packet_size, opts);

    print_stats();
    close(sockfd);
    return g_stats.received > 0 ? 0 : 1;
}
