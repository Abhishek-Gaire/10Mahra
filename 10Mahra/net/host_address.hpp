// net/host_address.hpp — #12: find the address friends should join on Wi-Fi
// or a personal hotspot. Never returns loopback; prefers private LAN addresses
// and Wi-Fi/hotspot interfaces over virtual adapters.
#pragma once

#include <string>
#include <vector>

namespace nepali {

struct HostAddress {
    std::string address;   // dotted IPv4
    std::string iface;     // interface name (empty on some platforms)
    bool privateLan = false;
};

std::vector<HostAddress> hostAddresses();
std::string preferredHostAddress();

}  // namespace nepali
