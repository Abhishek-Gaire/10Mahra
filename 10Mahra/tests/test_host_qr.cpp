// tests/test_host_qr.cpp — #12: host address discovery and the header-only
// QR encoder. Neither needs a window, a server or a QR library.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest.h>

#include <string>

#include "host_address.hpp"
#include "qr_code.hpp"

using namespace nepali;

TEST_CASE("QR encodes a LAN URL with valid function patterns") {
    QrCode qr;
    REQUIRE(encodeQr("http://192.168.43.1:8080/", qr));
    CHECK(qr.size == 25);  // version 2 (25x25)
    CHECK(qr.m.size() == static_cast<std::size_t>(qr.size * qr.size));

    // Three finders with their light separators.
    CHECK(qr.dark(0, 0));
    CHECK(qr.dark(6, 0));
    CHECK_FALSE(qr.dark(7, 0));
    CHECK(qr.dark(qr.size - 1, 0));
    CHECK(qr.dark(0, qr.size - 1));

    // Format information for level L / mask 0 is 0x77C4.
    const int f = 0x77C4;
    CHECK(static_cast<bool>(qr.dark(8, 2)) == (((f >> 2) & 1) != 0));
    CHECK(static_cast<bool>(qr.dark(0, 8)) == (((f >> 14) & 1) != 0));
    CHECK(qr.dark(8, qr.size - 8));  // fixed dark module

    QrCode other;
    REQUIRE(encodeQr("http://10.0.0.2:8080/", other));
    CHECK(qr.m != other.m);  // payload actually reaches the data modules
}

TEST_CASE("QR picks the smallest fitting version and rejects oversized text") {
    QrCode small, big, tooBig;
    REQUIRE(encodeQr("hi", small));
    CHECK(small.size == 21);              // version 1
    REQUIRE(encodeQr(std::string(78, 'A'), big));
    CHECK(big.size == 33);                // version 4, level-L capacity
    CHECK_FALSE(encodeQr(std::string(79, 'A'), tooBig));
}

TEST_CASE("host addresses exclude loopback and prefer private LAN") {
    const auto list = hostAddresses();
    for (const HostAddress& a : list) {
        CHECK(a.address.rfind("127.", 0) != 0);
        CHECK(a.address.rfind("169.254", 0) != 0);
    }
    if (list.size() > 1) {
        const bool frontPrivate = list.front().privateLan;
        if (!frontPrivate) CHECK_FALSE(list.back().privateLan);
    }

    const std::string best = preferredHostAddress();
    if (best.empty()) CHECK(list.empty());
    else CHECK(best == list.front().address);
}
