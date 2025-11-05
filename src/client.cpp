#include "client.hpp"
#include <sys/socket.h>
#include <unistd.h>
#include <iostream>
#include <arpa/inet.h>

int create_downstream_socket(const sockaddr_in &downstream_addr)
{
    int sfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sfd < 0)
    {
        perror("socket");
        return -1;
    }

    if (connect(sfd, (const sockaddr *)&downstream_addr, sizeof(downstream_addr)) < 0)
    {
        perror("connect downstream");
        close(sfd);
        return -1;
    }

    return sfd;
}

void update_session_activity(Session &sess)
{
    sess.last_active = steady_clock::now();
}

void close_session(Session &sess)
{
    if (sess.sockfd >= 0)
    {
        close(sess.sockfd);
        sess.sockfd = -1;
    }
}
