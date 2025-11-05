#pragma once
#include <netinet/in.h>
#include <chrono>

using namespace std::chrono;

struct Session
{
    int sockfd;
    sockaddr_in client_addr;
    steady_clock::time_point last_active;
};

int create_downstream_socket(const sockaddr_in &downstream_addr);
void update_session_activity(Session &sess);
void close_session(Session &sess);
