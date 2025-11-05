#pragma once
#include "client.hpp"
#include <string>
#include <unordered_map>
#include <memory>
#include <sys/epoll.h>
#include <netinet/in.h>

struct SockKey
{
    in_addr_t ip;
    in_port_t port;
    bool operator==(SockKey const &o) const noexcept { return ip == o.ip && port == o.port; }
};

struct SockKeyHash
{
    size_t operator()(SockKey const &k) const noexcept
    {
        uint64_t v = ((uint64_t)k.ip << 32) | k.port;
        return std::hash<uint64_t>()(v);
    }
};

class RakNetServer
{
public:
    RakNetServer(const std::string &proxy_addr, const std::string &downstream_addr);
    bool start();

private:
    std::string proxy_arg;
    std::string downstream_arg;
    int listen_fd{-1};
    int epfd{-1};
    sockaddr_in listen_addr{};
    sockaddr_in downstream_addr{};

    std::unordered_map<SockKey, std::unique_ptr<Session>, SockKeyHash> sessions;
    std::unordered_map<int, SockKey> sockfd_to_client;

    static bool on_packet_from_client(uint8_t *buf, ssize_t &len, const sockaddr_in &client);
    static bool on_packet_from_server(uint8_t *buf, ssize_t &len, const sockaddr_in &client);

    bool setup_listen();
    void main_loop();
};
