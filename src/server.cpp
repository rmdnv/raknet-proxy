#include "server.hpp"
#include "client.hpp"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <iostream>
#include <vector>
#include <cstring>

using namespace std::chrono;

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static bool resolve_host_port(const std::string &hostport, sockaddr_in &out_addr, bool passive = false)
{
    auto pos = hostport.rfind(':');
    if (pos == std::string::npos)
        return false;
    std::string host = hostport.substr(0, pos), port_str = hostport.substr(pos + 1);
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (passive)
        hints.ai_flags = AI_PASSIVE;
    int err = getaddrinfo(host.c_str(), port_str.c_str(), &hints, &res);
    if (err != 0 || res == nullptr)
    {
        std::cerr << "getaddrinfo " << hostport << " failed: " << gai_strerror(err) << "\n";
        return false;
    }
    memcpy(&out_addr, res->ai_addr, sizeof(sockaddr_in));
    freeaddrinfo(res);
    return true;
}

RakNetServer::RakNetServer(const std::string &proxy, const std::string &downstream)
    : proxy_arg(proxy), downstream_arg(downstream) {}

bool RakNetServer::start()
{
    if (!resolve_host_port(proxy_arg, listen_addr, true))
        return false;
    if (!resolve_host_port(downstream_arg, downstream_addr))
        return false;
    return setup_listen();
}

bool RakNetServer::setup_listen()
{
    listen_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (listen_fd < 0)
    {
        perror("socket");
        return false;
    }
    if (set_nonblocking(listen_fd) < 0)
    {
        perror("fcntl");
        close(listen_fd);
        return false;
    }
    if (bind(listen_fd, (sockaddr *)&listen_addr, sizeof(listen_addr)) < 0)
    {
        perror("bind");
        close(listen_fd);
        return false;
    }

    epfd = epoll_create1(0);
    if (epfd < 0)
    {
        perror("epoll_create1");
        close(listen_fd);
        return false;
    }

    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = listen_fd;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev) < 0)
    {
        perror("epoll_ctl");
        close(listen_fd);
        close(epfd);
        return false;
    }

    std::cout << "Proxy listening on " << inet_ntoa(listen_addr.sin_addr) << ":" << ntohs(listen_addr.sin_port)
              << " forwarding to " << inet_ntoa(downstream_addr.sin_addr) << ":" << ntohs(downstream_addr.sin_port) << "\n";

    main_loop();
    return true;
}

bool RakNetServer::on_packet_from_client(uint8_t *buf, ssize_t &len, const sockaddr_in &client)
{
    (void)buf;
    (void)len;
    (void)client;
    return true;
}
bool RakNetServer::on_packet_from_server(uint8_t *buf, ssize_t &len, const sockaddr_in &client)
{
    (void)buf;
    (void)len;
    (void)client;
    return true;
}

void RakNetServer::main_loop()
{
    epoll_event events[1024];
    uint8_t buffer[65536];
    auto nowf = []()
    { return steady_clock::now(); };

    while (true)
    {
        int n = epoll_wait(epfd, events, 1024, 1000);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < n; i++)
        {
            int fd = events[i].data.fd;

            if (fd == listen_fd)
            {
                sockaddr_in client_addr{};
                socklen_t client_len = sizeof(client_addr);
                ssize_t len = recvfrom(listen_fd, buffer, sizeof(buffer), 0, (sockaddr *)&client_addr, &client_len);
                if (len <= 0)
                    continue;

                SockKey key{client_addr.sin_addr.s_addr, client_addr.sin_port};

                if (sessions.find(key) == sessions.end())
                {
                    int sfd = create_downstream_socket(downstream_addr);
                    if (sfd < 0)
                        continue;
                    if (set_nonblocking(sfd) < 0)
                    {
                        perror("fcntl");
                        close(sfd);
                        continue;
                    }

                    epoll_event evs{};
                    evs.events = EPOLLIN;
                    evs.data.fd = sfd;
                    if (epoll_ctl(epfd, EPOLL_CTL_ADD, sfd, &evs) < 0)
                    {
                        perror("epoll_ctl");
                        close(sfd);
                        continue;
                    }

                    auto sess = std::make_unique<Session>();
                    sess->sockfd = sfd;
                    sess->client_addr = client_addr;
                    update_session_activity(*sess);
                    sessions.emplace(key, std::move(sess));
                    sockfd_to_client.emplace(sfd, key);

                    std::cout << "[+] New session " << inet_ntoa(client_addr.sin_addr) << ":" << ntohs(client_addr.sin_port) << "\n";
                }

                auto &sess = sessions.at(key);
                update_session_activity(*sess);

                ssize_t mod_len = len;
                if (!on_packet_from_client(buffer, mod_len, client_addr))
                    continue;

                ssize_t sent = send(sess->sockfd, buffer, mod_len, 0);
                if (sent < 0)
                    perror("send downstream");
            }
            else
            {
                int sfd = fd;
                auto itc = sockfd_to_client.find(sfd);
                if (itc == sockfd_to_client.end())
                    continue;

                SockKey ck = itc->second;
                auto sit = sessions.find(ck);
                if (sit == sessions.end())
                    continue;
                auto &sess = sit->second;

                ssize_t rlen = recv(sfd, buffer, sizeof(buffer), 0);
                if (rlen <= 0)
                {
                    if (rlen != 0 && errno != EAGAIN && errno != EWOULDBLOCK)
                        perror("recv downstream");
                    continue;
                }

                update_session_activity(*sess);
                ssize_t mod_len = rlen;
                if (!on_packet_from_server(buffer, mod_len, sess->client_addr))
                    continue;

                ssize_t sent = sendto(listen_fd, buffer, mod_len, 0, (sockaddr *)&sess->client_addr, sizeof(sess->client_addr));
                if (sent < 0)
                    perror("sendto client");
            }
        }

        auto tn = nowf();
        std::vector<SockKey> expired;
        for (auto &p : sessions)
        {
            auto dur = std::chrono::duration_cast<std::chrono::seconds>(tn - p.second->last_active).count();
            if (dur >= 60)
                expired.push_back(p.first);
        }

        for (auto &k : expired)
        {
            auto it = sessions.find(k);
            if (it == sessions.end())
                continue;

            auto addr = it->second->client_addr;
            int sfd = it->second->sockfd;

            close_session(*it->second);
            epoll_ctl(epfd, EPOLL_CTL_DEL, sfd, nullptr);
            sockfd_to_client.erase(sfd);

            std::cout << "[-] Expiring session "
                      << inet_ntoa(addr.sin_addr) << ":" << ntohs(addr.sin_port) << "\n";

            sessions.erase(it);
        }
    }
}
