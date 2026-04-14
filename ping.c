#include "ft_ping.h"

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

static void send_ping(int sockfd, struct sockaddr_in *addr, int seq) {
    char packet[PACKET_SIZE];
    memset(packet, 0, PACKET_SIZE);

    struct icmphdr *icmp = (struct icmphdr *)packet;
    icmp->type = ICMP_ECHO;
    icmp->code = 0;
    icmp->un.echo.id = htons(getpid() & 0xFFFF);
    icmp->un.echo.sequence = htons(seq);
    icmp->checksum = 0;
    icmp->checksum = checksum(packet, PACKET_SIZE);

    if (sendto(sockfd, packet, PACKET_SIZE, 0,
               (struct sockaddr *)addr, sizeof(*addr)) < 0) {
        perror("sendto");
    }
}

static void recv_ping(int sockfd, char *ip) {
    char recv_buf[1024];
    struct sockaddr_in recv_addr;
    socklen_t addr_len = sizeof(recv_addr);

    ssize_t bytes = recvfrom(sockfd, recv_buf, sizeof(recv_buf), 0,
                             (struct sockaddr *)&recv_addr, &addr_len);
    if (bytes > 0) {
        struct iphdr *ip_hdr = (struct iphdr *)recv_buf;
        int ip_header_len = ip_hdr->ihl * 4;
        struct icmphdr *reply = (struct icmphdr *)(recv_buf + ip_header_len);

        if (reply->type == ICMP_ECHOREPLY) {
            printf("%ld bytes from %s: icmp_seq=%d ttl=%d\n",
                   bytes - ip_header_len, ip,
                   ntohs(reply->un.echo.sequence),
                   ip_hdr->ttl);
        }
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

    send_ping(sockfd, addr, 0);
    recv_ping(sockfd, ip);

    close(sockfd);
    freeaddrinfo(res);
}
