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

static void send_ping(int sockfd, struct sockaddr_in *addr, int seq) {
    char packet[PACKET_SIZE];
    memset(packet, 0, PACKET_SIZE);

    struct icmphdr *icmp = (struct icmphdr *)packet;
    icmp->type = ICMP_ECHO;
    icmp->code = 0;
    icmp->un.echo.id = htons(getpid() & 0xFFFF);
    icmp->un.echo.sequence = htons(seq);

    struct timeval *tp = (struct timeval *)(packet + sizeof(struct icmphdr));
    gettimeofday(tp, NULL);

    icmp->checksum = 0;
    icmp->checksum = checksum(packet, PACKET_SIZE);

    if (sendto(sockfd, packet, PACKET_SIZE, 0,
               (struct sockaddr *)addr, sizeof(*addr)) < 0) {
        perror("sendto");
    }
    g_stats.sent++;
}

static void recv_ping(int sockfd, char *ip) {
    char recv_buf[1024];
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
    }
}

void ping(char *target, int flag) {
    (void)flag;

    struct addrinfo hints, *res;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_RAW;
    hints.ai_protocol = IPPROTO_ICMP;

    int ret = getaddrinfo(target, NULL, &hints, &res);
    if (ret != 0) {
        fprintf(stderr, "ft_ping: %s: %s\n", target, gai_strerror(ret));
        return;
    }

    struct sockaddr_in *addr = (struct sockaddr_in *)res->ai_addr;
    int sockfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
    if (sockfd < 0) {
        perror("socket");
        freeaddrinfo(res);
        return;
    }

    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr->sin_addr, ip, INET_ADDRSTRLEN);
    printf("PING %s (%s): %d data bytes\n", target, ip, PING_DATA_SIZE);

    memset(&g_stats, 0, sizeof(g_stats));
    g_stats.target = target;

    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sa.sa_flags = 0;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = sigalrm_handler;
    sigaction(SIGALRM, &sa, NULL);

    int seq = 0;
    while (g_running) {
        if (g_send_now) {
            g_send_now = 0;
            send_ping(sockfd, addr, seq++);
            alarm(1);
        }
        recv_ping(sockfd, ip);
    }

    print_stats();
    close(sockfd);
    freeaddrinfo(res);
}
