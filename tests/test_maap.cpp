// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
// IEEE 1722-2016 Table B.7; IEEE 1722-2016 B.2
#include <gtest/gtest.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "maap.h"

namespace {
using Frame = std::array<std::uint8_t, 60>;
constexpr std::uint64_t kMac = 0x020000000080ULL;
constexpr std::uint64_t kPeer = 0x060000000040ULL;
constexpr std::uint64_t kBase = 0x91e0f0000100ULL;

void put(Frame& f, unsigned at, unsigned n, std::uint64_t value) {
    for (unsigned i = 0; i < n; ++i) f.at(at + n - 1 - i) = static_cast<std::uint8_t>(value >> (8 * i));
}

std::uint64_t field(const Frame& f, unsigned at, unsigned n) {
    std::uint64_t value = 0;
    for (unsigned i = 0; i < n; ++i) value = value * 256 + f.at(at + i);
    return value;
}

Frame pdu(unsigned type, std::uint64_t requested = kBase, unsigned count = 8,
          std::uint64_t peer = kPeer, std::uint64_t destination = MAAP_MULTICAST) {
    Frame f{};
    put(f, 0, 6, destination);
    put(f, 6, 6, peer);
    f[12] = 0x22; f[13] = 0xf0; f[14] = 0xfe;
    f[15] = static_cast<std::uint8_t>(type); f[16] = 8; f[17] = 16;
    put(f, 26, 6, requested); put(f, 32, 2, count);
    if (type == 2) { put(f, 34, 6, requested); put(f, 40, 2, count); }
    return f;
}

struct CoreRig {
    maap core{};
    maap_ports ports{};
    std::vector<Frame> frames;
    std::vector<std::uint32_t> delays;
    std::uint32_t clock = 17;
    unsigned stops = 0, published = 0, last_count = 0;
    bool room = true;
    bool valid = false;
    bool recurse = false;

    CoreRig() {
        ports.ctx = this;
        ports.send = [](void* ctx, unsigned interface, const std::uint8_t* f, std::size_t len) {
            auto& r = *static_cast<CoreRig*>(ctx);
            EXPECT_EQ(interface, 3u) << "interface identity";
            EXPECT_EQ(len, 60u) << "padded frame size";
            if (r.recurse) {
                maap_rx(&r.core, nullptr, 0);
                maap_timer_expired(&r.core);
                maap_release(&r.core);
                maap_port_operational(&r.core, false);
                EXPECT_FALSE(maap_begin(&r.core, kBase));
                EXPECT_TRUE(maap_poll(&r.core));
            }
            if (!r.room) return false;
            Frame copy{}; std::memcpy(copy.data(), f, len); r.frames.push_back(copy);
            return true;
        };
        ports.timer_start = [](void* ctx, unsigned interface, std::uint32_t ms) {
            auto& r = *static_cast<CoreRig*>(ctx);
            EXPECT_EQ(interface, 3u);
            r.delays.push_back(ms);
        };
        ports.timer_stop = [](void* ctx, unsigned) { ++static_cast<CoreRig*>(ctx)->stops; };
        ports.range = [](void* ctx, unsigned interface, std::uint64_t, std::uint16_t count, bool valid) {
            auto& r = *static_cast<CoreRig*>(ctx);
            EXPECT_EQ(interface, 3u);
            r.valid = valid; r.last_count = count; ++r.published;
        };
        ports.clock = [](void* ctx) { return static_cast<CoreRig*>(ctx)->clock; };
        EXPECT_TRUE(maap_init(&core, &ports, 3, kMac, 8));
    }
    void begin() { ASSERT_TRUE(maap_begin(&core, kBase)); }
    void acquire() {
        begin();
        for (unsigned k = 0; k < 3; ++k) maap_timer_expired(&core);
        ASSERT_EQ(core.state, MAAP_DEFEND);
        ASSERT_TRUE(valid);
    }
    void receive(const Frame& f, std::size_t len = 60) { maap_rx(&core, f.data(), len); }
};

// REQ: MAAP-02, MFMAAP-01
TEST(MaapCore, InitialAndThreeRetransmissions) {
    CoreRig r;
    EXPECT_EQ(r.core.state, MAAP_INITIAL);
    r.begin();
    ASSERT_EQ(r.frames.size(), 1u) << "initial PROBE is immediate";
    EXPECT_EQ(r.core.probe_count, 3u) << "three retransmissions remain";
    EXPECT_FALSE(r.valid) << "tentative range is not allocated";
    EXPECT_EQ(r.frames[0], pdu(1, kBase, 8, kMac)) << "B.2 complete PROBE bytes";
    for (unsigned k = 0; k < 3; ++k) {
        maap_timer_expired(&r.core);
        EXPECT_EQ(r.core.probe_count, 2u - k) << "retransmission decrements once";
        EXPECT_EQ(r.frames[k + 1], pdu(1, kBase, 8, kMac));
        if (k < 2) { EXPECT_FALSE(r.valid); }
    }
    ASSERT_EQ(r.frames.size(), 5u) << "four PROBEs followed by ANNOUNCE";
    EXPECT_EQ(r.frames[4], pdu(3, kBase, 8, kMac)) << "B.2 complete ANNOUNCE bytes";
    EXPECT_TRUE(r.valid) << "accepted ANNOUNCE publishes allocation";
    maap_timer_expired(&r.core);
    EXPECT_EQ(r.frames.back(), pdu(3, kBase, 8, kMac)) << "periodic ANNOUNCE";
    EXPECT_FALSE(maap_poll(&r.core));
}

// REQ: MAAP-02
TEST(MaapCore, ConstantsStrictTimersAndSeed) {
    EXPECT_EQ(MAAP_PROBE_BASE_MS, 500u) << "probe base interval"; EXPECT_EQ(MAAP_PROBE_VARIATION_MS, 100u) << "probe interval variation";
    EXPECT_EQ(MAAP_ANNOUNCE_BASE_MS, 30000u) << "announce base interval"; EXPECT_EQ(MAAP_ANNOUNCE_VARIATION_MS, 2000u) << "announce interval variation";
    unsigned min_probe = 1000, max_probe = 0, min_announce = 40000, max_announce = 0;
    for (unsigned seed = 0; seed < 5000; ++seed) {
        CoreRig a; CoreRig b; a.clock = seed; b.clock = seed;
        a.acquire(); b.acquire();
        EXPECT_EQ(a.delays, b.delays) << "seeded deterministic schedule";
        for (auto delay : a.delays) {
            if (delay < 1000) { min_probe = std::min(min_probe, delay); max_probe = std::max(max_probe, delay); }
            else { min_announce = std::min(min_announce, delay); max_announce = std::max(max_announce, delay); }
        }
    }
    EXPECT_EQ(min_probe, 511u) << "clock seed spans the probe interval"; EXPECT_EQ(max_probe, 589u);
    EXPECT_EQ(min_announce, 30011u); EXPECT_EQ(max_announce, 31989u);
    CoreRig zero;
    zero.clock = 0u - static_cast<std::uint32_t>(kMac);
    zero.begin(); EXPECT_NE(zero.core.rng, 0u) << "zero sum cannot lock generator";
}

class MaapCell : public ::testing::TestWithParam<int> {};
// REQ: MAAP-03, MFMAAP-01
TEST_P(MaapCell, TableB7) {
    int key = GetParam();
    const unsigned state = key / 6, type = key % 3 + 1;
    const bool local_wins = key % 6 >= 3;
    CoreRig r;
    if (state == 0) { r.begin(); maap_release(&r.core); }
    if (state == 1) r.begin();
    if (state == 2) r.acquire();
    auto before = r.frames.size();
    auto base = r.core.base;

    auto peer = local_wins ? 0x0200000000c0ULL : kPeer;
    r.receive(pdu(type, kBase, 8, peer, type == 2 ? kMac : MAAP_MULTICAST));
    const bool defend = state == 2 && type == 1;
    const bool restart = state != 0 && !defend &&
                         ((state == 1 && type != 1) || !local_wins);
    EXPECT_EQ(r.core.conflicts, restart ? 1u : 0u) << "Table B.7 conflict decision";
    EXPECT_EQ(r.frames.size(), before + ((defend || restart) ? 1u : 0u)) << "Table B.7 output count";
    if (restart) {
        EXPECT_EQ(r.core.state, MAAP_PROBE); EXPECT_FALSE(r.valid);
        EXPECT_EQ(r.core.probe_count, 3u);
        EXPECT_EQ(r.frames.back()[15], 1u) << "loss restarts with PROBE";
    } else {
        EXPECT_EQ(r.core.state, static_cast<maap_state>(state));
        EXPECT_EQ(r.core.base, base);
    }
    if (defend) { EXPECT_EQ(field(r.frames.back(), 0, 6), peer) << "DEFEND uses PROBE source"; }
}
INSTANTIATE_TEST_SUITE_P(AllStates, MaapCell, ::testing::Range(0, 18));

// REQ: MAAP-03
TEST(MaapCore, ReverseOctetPriority) {
    CoreRig r; r.begin();
    r.receive(pdu(1, kBase, 8, 0x040000000040ULL));
    EXPECT_EQ(r.core.conflicts, 1u) << "least significant octet decides first";
    CoreRig equal; equal.begin(); equal.receive(pdu(1, kBase, 8, kMac));
    EXPECT_EQ(equal.core.conflicts, 1u) << "equal MAC is not lower";
}

// REQ: MAAP-03
TEST(MaapCore, PriorityAfterTiedOctets) {
    constexpr std::uint64_t local = 0x024040404080ULL;
    for (unsigned octet = 0; octet < 6; ++octet) {
        for (bool wins : {false, true}) {
            CoreRig r;
            ASSERT_TRUE(maap_init(&r.core, &r.ports, 3, local, 8));
            r.begin();
            const auto step = std::uint64_t{octet == 0 ? 2u : 1u} << (8 * (5 - octet));
            const auto peer = wins ? local + step : local - step;
            r.receive(pdu(1, kBase, 8, peer));
            EXPECT_EQ(r.core.conflicts, wins ? 0u : 1u)
                << "every reversed octet decides, including first: " << octet;
        }
    }
}

// REQ: MAAP-02
TEST(MaapCore, RestartDrawsNewRange) {
    CoreRig r; r.acquire();
    r.receive(pdu(3));
    EXPECT_EQ(r.core.conflicts, 1u);
    EXPECT_NE(r.core.base, kBase) << "fixed seed Restart draws a new range";
    EXPECT_GE(r.core.base, MAAP_POOL_BASE);
    EXPECT_LE(r.core.base + 8, MAAP_POOL_BASE + MAAP_POOL_SIZE);
    ASSERT_EQ(r.frames.size(), 6u);
    EXPECT_EQ(field(r.frames.back(), 26, 6), r.core.base);
    EXPECT_EQ(r.frames.back()[15], 1u);
}

// REQ: MAAP-02
TEST(MaapCore, UniformDrawRejectsIncompleteBucket) {
    CoreRig r;

    r.clock = 0x5e6cfc67u;
    r.begin();
    EXPECT_EQ(r.core.rng, 0x0003e01fu) << "incomplete random bucket rejected";
    EXPECT_EQ(r.core.last_delay_ms, 587u) << "draw uses the next complete-bucket word";
}

// REQ: MAAP-03, MFMAAP-01
TEST(MaapCore, DefendEchoAndIntersection) {
    CoreRig r; r.acquire();
    for (const auto& range : std::array<std::array<unsigned, 3>, 4>{{
             {0xfc, 8, 4}, {0x104, 8, 4}, {0xf8, 32, 8}, {0x102, 2, 2}}}) {
        auto req = MAAP_POOL_BASE + range[0];
        r.receive(pdu(1, req, range[1]));
        auto expected = pdu(2, req, range[1], kMac, kPeer);
        put(expected, 34, 6, std::max(req, kBase)); put(expected, 40, 2, range[2]);
        EXPECT_EQ(r.frames.back(), expected) << "echo request and exact intersection";
    }
}

// REQ: MAAP-03
TEST(MaapCore, DisjointAdjacentZeroAndDefendRange) {
    CoreRig r; r.acquire(); const auto n = r.frames.size();
    r.receive(pdu(1, kBase + 8, 1)); r.receive(pdu(1, kBase - 8, 8));
    r.receive(pdu(1, kBase + 2, 0)); r.receive(pdu(3, MAAP_POOL_BASE + 1000, 8));
    EXPECT_EQ(r.frames.size(), n) << "half open intervals and zero count do not conflict";
    auto f = pdu(2); put(f, 34, 6, kBase + 8); r.receive(f);
    EXPECT_EQ(r.core.conflicts, 0u) << "DEFEND tests conflict fields";
    put(f, 26, 6, kBase + 1000); put(f, 34, 6, kBase); r.receive(f);
    EXPECT_EQ(r.core.conflicts, 1u) << "DEFEND conflict wins over echoed request";
}

// REQ: MAAP-01
TEST(MaapCore, MalformedAndVersionCompatibility) {
    CoreRig r; r.begin();
    std::vector<Frame> bad;
    for (auto pair : std::array<std::array<unsigned, 2>, 10>{{
             {12, 0x81}, {14, 0xff}, {15, 0x81}, {15, 0}, {15, 4}, {17, 15}, {17, 40},
             {0, 0x92}, {17, 20}, {6, 7}}}) {
        auto f = pdu(1); f[pair[0]] = static_cast<std::uint8_t>(pair[1]); bad.push_back(f);
    }
    for (unsigned length : {15u, 40u}) {
        auto f = pdu(1); f[16] = 56; f[17] = static_cast<std::uint8_t>(length); bad.push_back(f);
    }
    for (const auto& f : bad) r.receive(f);
    auto own = pdu(1, kBase, 8, kPeer, kMac); r.receive(own);
    auto foreign = pdu(2, kBase, 8, kPeer, kPeer); r.receive(foreign);
    for (unsigned len = 0; len < 42; ++len) r.receive(pdu(1), len);
    EXPECT_EQ(r.core.discarded, bad.size() + 44) << "malformed input is rejected";
    EXPECT_EQ(r.core.conflicts, 0u);
    for (unsigned version : {0u, 1u, 7u, 31u}) {
        CoreRig v; v.begin(); auto f = pdu(3); f[16] = static_cast<std::uint8_t>(version << 3);
        v.receive(f, 42); EXPECT_EQ(v.core.conflicts, 1u) << "B.2.3 recognized future and older messages";
    }
    CoreRig extended; extended.begin(); auto f = pdu(3); f[16] = 56; f[17] = 20;
    extended.receive(f); EXPECT_EQ(extended.core.conflicts, 1u) << "unknown extension ignored";
}

// IEEE 1722-2016 B.3.6.4; IEEE 1722-2016 Table B.7
// REQ: MAAP-01, MAAP-03
TEST(MaapCore, ZeroSourcePeer) {
    constexpr std::uint64_t kZero = 0;
    CoreRig announced; announced.acquire();
    announced.receive(pdu(3, kBase + 4, 8, kZero));
    EXPECT_EQ(announced.core.discarded, 0u) << "a zero source address is a peer's";
    EXPECT_EQ(announced.core.conflicts, 1u) << "its ANNOUNCE takes the range from a defender";
    EXPECT_EQ(announced.core.state, MAAP_PROBE);
    EXPECT_NE(announced.core.base, kBase) << "the restart draws a new range";
    EXPECT_FALSE(announced.valid);

    CoreRig defended; defended.begin();
    defended.receive(pdu(2, kBase, 8, kZero, kMac));
    EXPECT_EQ(defended.core.conflicts, 1u) << "its DEFEND answers our PROBE";
    EXPECT_NE(defended.core.base, kBase);

    CoreRig probing; probing.begin();
    probing.receive(pdu(3, kBase + 7, 8, kZero));
    EXPECT_EQ(probing.core.conflicts, 1u) << "its ANNOUNCE takes the range we probe";
    EXPECT_EQ(probing.core.state, MAAP_PROBE);
    EXPECT_NE(probing.core.base, kBase);

    CoreRig late; late.acquire();
    auto conflict = pdu(2, kBase, 8, kZero, kMac);
    put(conflict, 34, 6, kBase + 5); put(conflict, 40, 2, 3);
    const auto sent = late.frames.size();
    late.receive(conflict);
    EXPECT_EQ(late.core.conflicts, 1u) << "its late DEFEND takes the range from a defender";
    EXPECT_EQ(late.core.state, MAAP_PROBE);
    EXPECT_FALSE(late.valid) << "the range is withdrawn";
    ASSERT_EQ(late.frames.size(), sent + 1u);
    EXPECT_EQ(late.frames.back(), pdu(1, late.core.base, 8, kMac)) << "a PROBE for a new range";
    EXPECT_NE(late.core.base, kBase);

    CoreRig probed; probed.acquire();
    probed.receive(pdu(1, kBase + 4, 8, kZero));
    auto answer = pdu(2, kBase + 4, 8, kMac, kZero);
    put(answer, 34, 6, kBase + 4); put(answer, 40, 2, 4);
    EXPECT_EQ(probed.frames.back(), answer) << "its PROBE is answered to the zero address";
    EXPECT_EQ(probed.core.conflicts, 0u);
    EXPECT_TRUE(probed.valid) << "a defender keeps its range against a PROBE";

    CoreRig tied; tied.begin();
    tied.receive(pdu(1, kBase, 8, kZero));
    EXPECT_EQ(tied.core.conflicts, 1u) << "between two PROBEs the zero address compares lowest";
    EXPECT_NE(tied.core.base, kBase);

    CoreRig group; group.acquire();
    group.receive(pdu(3, kBase, 8, 0x010000000000ULL));
    EXPECT_EQ(group.core.discarded, 1u) << "a group source address is refused";
    EXPECT_EQ(group.core.conflicts, 0u);
}

// REQ: MAAP-02
TEST(MaapCore, InitAndPreferredRangeBounds) {
    CoreRig r;
    for (auto mac : {0ULL, 0x1000000000000ULL, 0x010000000001ULL})
        EXPECT_FALSE(maap_init(&r.core, &r.ports, 3, mac, 8)) << "invalid source MAC";
    EXPECT_FALSE(maap_init(&r.core, &r.ports, 256, kMac, 8));
    EXPECT_FALSE(maap_init(&r.core, &r.ports, 3, kMac, 0));
    EXPECT_FALSE(maap_init(&r.core, &r.ports, 3, kMac, 0xfe01));
    ASSERT_TRUE(maap_init(&r.core, &r.ports, 3, kMac, 8));
    EXPECT_FALSE(maap_begin(&r.core, MAAP_POOL_BASE - 1));
    EXPECT_FALSE(maap_begin(&r.core, MAAP_POOL_BASE + 0xfdf9)) << "range past pool end is refused";
    EXPECT_TRUE(maap_begin(&r.core, MAAP_POOL_BASE + 0xfdf8)) << "last legal range is accepted";
    EXPECT_EQ(r.core.base, MAAP_POOL_BASE + 0xfdf8) << "last legal range";
    auto n = r.frames.size(); EXPECT_TRUE(maap_begin(&r.core, kBase));
    EXPECT_EQ(r.frames.size(), n) << "Begin in PROBE ignored";
    CoreRig entire;
    ASSERT_TRUE(maap_init(&entire.core, &entire.ports, 3, kMac, 0xfe00));
    ASSERT_TRUE(maap_begin(&entire.core, 0)); EXPECT_EQ(entire.core.base, MAAP_POOL_BASE);
    CoreRig random; ASSERT_TRUE(maap_begin(&random.core, 0));
    EXPECT_GE(random.core.base, MAAP_POOL_BASE);
    EXPECT_LE(random.core.base + 8, MAAP_POOL_BASE + MAAP_POOL_SIZE);
}

// REQ: MAAP-04, MFMAAP-01, MFRECOVERY-01
TEST(MaapCore, ReleaseLossAndRetry) {
    CoreRig claimed; claimed.acquire();
    maap_port_operational(&claimed.core, true);
    EXPECT_FALSE(claimed.valid) << "loss of PortOperational invalidates the acquired address";
    CoreRig r; maap_release(&r.core); maap_port_operational(&r.core, false);
    r.valid = true;
    r.begin(); EXPECT_EQ(r.core.state, MAAP_INITIAL); EXPECT_TRUE(r.frames.empty());
    EXPECT_FALSE(r.valid) << "starting down withdraws the prior owner";
    maap_port_operational(&r.core, true); EXPECT_EQ(r.core.state, MAAP_PROBE);
    for (unsigned k = 0; k < 3; ++k) maap_timer_expired(&r.core);
    EXPECT_TRUE(r.valid) << "accepted ANNOUNCE publishes allocation";
    maap_port_operational(&r.core, true); EXPECT_EQ(r.core.state, MAAP_PROBE);
    EXPECT_FALSE(r.valid) << "PortOperational invalidates acquired address";
    maap_port_operational(&r.core, false);
    EXPECT_EQ(r.core.state, MAAP_INITIAL); EXPECT_EQ(r.last_count, 0u);
    maap_port_operational(&r.core, true); EXPECT_EQ(r.core.state, MAAP_PROBE);
    maap_release(&r.core); EXPECT_FALSE(r.core.enabled); EXPECT_EQ(r.last_count, 0u);
    maap_timer_expired(&r.core); EXPECT_EQ(r.core.stale_expiries, 1u);
    auto n = r.frames.size(); maap_port_operational(&r.core, true);
    EXPECT_EQ(r.frames.size(), n) << "released instance stays idle";
}

// IEEE 1722-2016 Table B.7
// REQ: MAAP-02
TEST(MaapCore, BeginBeforePortOperationalRetainsRange) {
    CoreRig r;
    maap_port_operational(&r.core, false);
    r.begin();
    EXPECT_TRUE(r.frames.empty());
    EXPECT_FALSE(maap_begin(&r.core, MAAP_POOL_BASE - 1));
    maap_port_operational(&r.core, true);
    ASSERT_EQ(r.frames.size(), 1u);
    EXPECT_EQ(r.core.base, kBase) << "Begin supplied range survives port down";
    EXPECT_EQ(r.frames[0], pdu(1, kBase, 8, kMac));
    r.receive(pdu(2));
    EXPECT_NE(r.core.base, kBase) << "saved range consumed before conflict Restart";
    maap_release(&r.core);
    maap_port_operational(&r.core, false);
    ASSERT_TRUE(maap_begin(&r.core, 0));
    maap_port_operational(&r.core, true);
    EXPECT_NE(r.core.base, kBase) << "new Begin without preferred range draws";
}

// REQ: MAAP-02, MFRECOVERY-01
TEST(MaapCore, LinkBounceDrawsAfterSuppliedRange) {
    CoreRig r;
    maap_port_operational(&r.core, false);
    r.begin();
    ASSERT_TRUE(r.frames.empty());
    maap_port_operational(&r.core, true);
    ASSERT_EQ(r.frames.size(), 1u);
    EXPECT_EQ(r.frames.back(), pdu(1, kBase, 8, kMac));
    maap_port_operational(&r.core, false);
    EXPECT_EQ(r.core.state, MAAP_INITIAL);
    EXPECT_FALSE(r.core.timer_running);
    EXPECT_EQ(r.frames.size(), 1u);
    maap_port_operational(&r.core, true);
    EXPECT_EQ(r.core.state, MAAP_PROBE);
    EXPECT_TRUE(r.core.timer_running);
    EXPECT_NE(r.core.base, kBase) << "link bounce draws after consuming supplied range";
    EXPECT_GE(r.core.base, MAAP_POOL_BASE);
    EXPECT_LE(r.core.base + 8, MAAP_POOL_BASE + MAAP_POOL_SIZE);
    ASSERT_EQ(r.frames.size(), 2u);
    EXPECT_EQ(r.frames.back(), pdu(1, r.core.base, 8, kMac));
}

// REQ: MAAP-04
TEST(MaapCore, StalledOutputRetainsOrderAndOriginalExpiry) {
    CoreRig r; r.room = false; r.begin();
    EXPECT_EQ(r.core.queued, 1u);
    maap_timer_expired(&r.core); EXPECT_TRUE(r.core.expiry_owed);
    maap_timer_expired(&r.core); EXPECT_EQ(r.core.stale_expiries, 1u);
    EXPECT_TRUE(maap_poll(&r.core)); EXPECT_TRUE(r.frames.empty());
    r.room = true;
    EXPECT_TRUE(maap_poll(&r.core)) << "original expiry remains owed";
    EXPECT_FALSE(maap_poll(&r.core));
    EXPECT_EQ(r.frames.size(), 2u); EXPECT_EQ(r.core.probe_count, 2u);
    maap_timer_expired(&r.core); r.room = false; maap_timer_expired(&r.core);
    EXPECT_FALSE(r.valid) << "allocation waits for committed ANNOUNCE";
    EXPECT_EQ(r.core.queued, 2u);
    r.room = true; EXPECT_FALSE(maap_poll(&r.core)); EXPECT_TRUE(r.valid);
    ASSERT_EQ(r.frames.size(), 5u) << "both owed frames and ANNOUNCE leave once room returns";
    EXPECT_EQ(r.frames[3][15], 1u) << "last PROBE precedes ANNOUNCE"; EXPECT_EQ(r.frames[4][15], 3u) << "ANNOUNCE follows the final PROBE";
}

// REQ: MAAP-04
TEST(MaapCore, QueueBoundAndWithdrawal) {
    CoreRig r; r.acquire(); r.room = false;
    for (unsigned k = 0; k < MAAP_QUEUE_FRAMES + 1; ++k) r.receive(pdu(1));
    EXPECT_EQ(r.core.queued, MAAP_QUEUE_FRAMES);
    EXPECT_EQ(r.core.overflow, 1u) << "overload is counted as failure";
    r.room = true; auto n = r.frames.size(); EXPECT_TRUE(maap_poll(&r.core));
    EXPECT_EQ(r.frames.size(), n + 2) << "poll has bounded work";
    maap_release(&r.core); EXPECT_EQ(r.core.queued, 0u) << "release clears pending output"; EXPECT_FALSE(maap_poll(&r.core));
    CoreRig loss; loss.acquire(); loss.room = false; loss.receive(pdu(1)); loss.receive(pdu(3));
    EXPECT_EQ(loss.core.queued, 1u) << "lost range output replaced by new PROBE";
    loss.room = true; maap_poll(&loss.core); EXPECT_EQ(loss.frames.back()[15], 1u);
}

// REQ: PORT-01
TEST(MaapCore, ReentrantPortsAreCountedAndIgnored) {
    CoreRig r; r.recurse = true; r.begin();
    EXPECT_EQ(r.core.reentries, 6u) << "all input guards fire";
    EXPECT_EQ(r.core.state, MAAP_PROBE); EXPECT_TRUE(r.core.timer_running);
    EXPECT_EQ(r.frames.size(), 1u); EXPECT_TRUE(r.core.enabled);
}

// IEEE 1722-2016 Table B.7
// REQ: MAAP-02, MFRECOVERY-01
TEST(MaapCore, LinkBounceReprobesHeldRange) {
    CoreRig r; r.acquire();
    const auto n = r.frames.size();
    maap_port_operational(&r.core, false);
    EXPECT_FALSE(r.valid) << "the held range is withdrawn while the link is down";
    maap_port_operational(&r.core, true);
    maap_port_operational(&r.core, false);
    maap_port_operational(&r.core, true);
    for (unsigned k = 0; k < 3; ++k) {
        EXPECT_FALSE(r.valid) << "no allocation before the walk ends";
        maap_timer_expired(&r.core);
    }
    ASSERT_EQ(r.frames.size(), n + 6) << "a PROBE cut short by a second loss, then four PROBEs and ANNOUNCE";
    for (auto k = n; k < n + 5; ++k) EXPECT_EQ(r.frames[k], pdu(1, kBase, 8, kMac)) << "PROBE for the held range";
    EXPECT_EQ(r.frames.back(), pdu(3, kBase, 8, kMac));
    EXPECT_TRUE(r.valid) << "the held range is allocated again after the full walk";
    EXPECT_EQ(r.core.conflicts, 0u);
}

// REQ: MAAP-03, MFRECOVERY-01
TEST(MaapCore, ConflictDuringReprobeDraws) {
    CoreRig r; r.acquire();
    maap_port_operational(&r.core, false);
    maap_port_operational(&r.core, true);
    ASSERT_EQ(r.core.base, kBase) << "the held range is probed again";
    r.receive(pdu(3));
    EXPECT_EQ(r.core.conflicts, 1u);
    EXPECT_NE(r.core.base, kBase) << "a conflict's Restart! draws a new range";
    EXPECT_EQ(r.core.preferred, 0u);
    EXPECT_EQ(r.frames.back(), pdu(1, r.core.base, 8, kMac));
    maap_port_operational(&r.core, false);
    maap_port_operational(&r.core, true);
    EXPECT_NE(r.core.base, kBase) << "the lost range is not supplied again";
}

// REQ: MAAP-04
TEST(MaapCore, ReleaseForgetsHeldRange) {
    CoreRig r; r.acquire();
    maap_port_operational(&r.core, false);
    maap_release(&r.core);
    ASSERT_TRUE(maap_begin(&r.core, 0));
    maap_port_operational(&r.core, true);
    EXPECT_NE(r.core.base, kBase) << "Begin! after Release! draws";
}

// IEEE 1722-2016 Table B.7
// REQ: MAAP-02, MFRECOVERY-01
TEST(MaapCore, BeginAfterLossForgetsHeldRange) {
    CoreRig r; r.acquire();
    maap_port_operational(&r.core, false);
    ASSERT_TRUE(maap_begin(&r.core, 0));
    maap_port_operational(&r.core, true);
    EXPECT_NE(r.core.base, kBase) << "Begin! without a range after a loss draws";

    CoreRig s; s.acquire();
    const std::uint64_t other = kBase + 0x100;
    maap_port_operational(&s.core, false);
    ASSERT_TRUE(maap_begin(&s.core, other));
    maap_port_operational(&s.core, true);
    ASSERT_EQ(s.core.base, other) << "Begin!'s own range is probed";
    maap_port_operational(&s.core, false);
    maap_port_operational(&s.core, true);
    EXPECT_NE(s.core.base, kBase) << "the range held before Begin! is not supplied again";
}

// IEEE 1722-2016 Table B.7
// REQ: MAAP-02
TEST(MaapCore, PortOperationalInDefendDraws) {
    CoreRig r; r.acquire();
    maap_port_operational(&r.core, false);
    maap_port_operational(&r.core, true);
    for (unsigned k = 0; k < 3; ++k) maap_timer_expired(&r.core);
    ASSERT_EQ(r.core.state, MAAP_DEFEND);
    ASSERT_EQ(r.core.base, kBase);
    maap_port_operational(&r.core, true);
    EXPECT_EQ(r.core.state, MAAP_PROBE);
    EXPECT_NE(r.core.base, kBase) << "PortOperational! in DEFEND restarts with a draw";
}

}
