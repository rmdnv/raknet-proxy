#include "server.hpp"
#include <iostream>

int main(int argc, char **argv)
{
    if (argc != 3)
    {
        std::cerr << "Usage: " << argv[0] << " <proxy_address> <downstream_address>\n";
        return 1;
    }

    RakNetServer proxy(argv[1], argv[2]);
    if (!proxy.start())
    {
        std::cerr << "Failed to start proxy\n";
        return 1;
    }
    return 0;
}
