// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
// Milan v1.2 5.5.3.5; Milan v1.2 Table 5.26

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

#include "acmp.h"
#include "acmp_fake.hpp"

using namespace acmp_test;

extern "C" void ctrl_reentry_assert(const char* module) {
    static_cast<void>(module);
}

namespace {

constexpr unsigned kSinks = 8u;
constexpr unsigned kOther = kSinks;

std::uint32_t state_drawing(std::uint32_t ms) {
    for (std::uint32_t s = 1;; ++s) {
        std::uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        if ((((x >> 16) * (spec::TMR_DELAY_MAX_MS + 1u)) >> 16) == ms) {
            return s;
        }
    }
}

unsigned served_of(unsigned left) {
    return std::min(static_cast<unsigned>(ACMP_EXPIRIES_PER_CALL), left);
}

unsigned due_calls(unsigned timers) {
    unsigned calls = 0;
    for (; timers != 0u; timers -= served_of(timers)) {
        ++calls;
    }
    return calls;
}

class AcmpExpiry : public ::testing::Test {
 protected:
    void SetUp() override {
        fk = Fake{};
        cfg = acmp_config{};
        cfg.entity_id = kOwn;
        cfg.n_interfaces = 2;
        cfg.mac[0] = kMac0;
        cfg.mac[1] = kMac1;
        cfg.n_sinks = kSinks + 1u;
        cfg.sink_interface[kOther] = 1u;
        ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
    }

    void rx(const Pdu& p, unsigned interface = 0) {
        auto f = acmpdu(p);
        static_cast<void>(acmp_rx(&a, interface, f.data(), f.size()));
    }
    void bind(unsigned k, std::uint64_t talker = kTkA) {
        Pdu p;
        p.msg = spec::MSG_BIND_RX_COMMAND;
        p.controller = kCtl1;
        p.talker = talker;
        p.listener = kOwn;
        p.talker_uid = 1u;
        p.listener_uid = static_cast<std::uint16_t>(k);
        rx(p, a.sinks[k].interface);
    }
    void answer(unsigned k, std::uint8_t status = spec::STATUS_SUCCESS) {
        const acmp_sink& s = a.sinks[k];
        Pdu p;
        p.msg = spec::MSG_PROBE_TX_RESPONSE;
        p.status = status;
        p.controller = s.probe_controller;
        p.talker = s.probe_talker;
        p.listener = kOwn;
        p.talker_uid = s.probe_talker_uid;
        p.listener_uid = static_cast<std::uint16_t>(k);
        p.seq = s.probe_seq;
        p.stream_id = kSid + k;
        p.dest_mac = kDa + k;
        p.vlan = 2u;
        rx(p, s.interface);
    }
    void available(std::uint64_t talker = kTkA, std::uint8_t valid_time = 1u) {
        Adp d;
        d.entity = talker;
        d.valid_time = valid_time;
        auto f = adpdu(d);
        acmp_adp_rx(&a, 0, f.data(), f.size());
    }
    void call(unsigned interface = 0) {
        fk.clear();
        acmp_timer_expired(&a, interface);
    }
    unsigned probed(unsigned n) const { return read(fk.sent[n].bytes.data()).listener_uid; }

    acmp a{};
    acmp_config cfg{};
};

// REQ: ACMP-15
TEST_F(AcmpExpiry, TheLongestOverdueTimersLeaveFirstAcrossTheClockWrap) {
    const std::array<unsigned, kSinks> order{5u, 2u, 7u, 0u, 3u, 6u, 1u, 4u};
    const std::array<std::uint32_t, kSinks> at{0u, 1u, 2u, 3u, 3u, 4u, 5u, 6u};
    const std::uint32_t first = 0u - 4u;
    for (unsigned n = 0; n < kSinks; ++n) {
        fk.now = first - spec::TMR_NO_RESP_MS + at[n];
        bind(order[n]);
        ASSERT_EQ(a.sinks[order[n]].timer_deadline, first + at[n]) << "X1 eight retries due on both sides of the wrap";
    }
    fk.now = 10u;
    unsigned done = 0;
    while (done < kSinks) {
        const unsigned serves = served_of(kSinks - done);
        call();
        ASSERT_EQ(fk.sent.size(), serves) << "X1 one call serves at most ACMP_EXPIRIES_PER_CALL due timers";
        for (unsigned n = 0; n < serves; ++n) {
            EXPECT_EQ(probed(n), order[done + n]) << "X1 the longest overdue timer first, the lowest sink on a tie";
        }
        done += serves;
        for (unsigned n = done; n < kSinks; ++n) {
            const acmp_sink& s = a.sinks[order[n]];
            EXPECT_TRUE(s.state == ACMP_PRB_W_RESP && s.timer_deadline == first + at[n])
                << "X1 a timer left for a later call keeps its state and its deadline";
        }
        const std::uint32_t next = done < kSinks ? first + at[done] : 10u + spec::TMR_NO_RESP_MS;
        EXPECT_TRUE(fk.count(Call::TIMER) == 1u && fk.armed[0] && fk.at[0] == next)
            << "X1 the port gets the oldest deadline left, also when it is past";
        fk.now += 2u;
    }
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, AnAgedDiscoveryCountsAndTheRestStayDue) {
    for (unsigned k = 0; k < kSinks; ++k) {
        bind(k);
        answer(k);
    }
    available();
    const std::uint32_t ends = fk.now + spec::VALID_TIME_UNIT_MS;
    fk.now = ends;
    for (unsigned done = 0; done < kSinks; fk.now += 2u) {
        done += served_of(kSinks - done);
        call();
        EXPECT_TRUE(fk.sent.empty()) << "X2 the end of a discovery sends no frame";
        for (unsigned k = 0; k < kSinks; ++k) {
            const acmp_sink& s = a.sinks[k];
            EXPECT_EQ(s.discovered, k >= done) << "X2 one call ends at most ACMP_EXPIRIES_PER_CALL discoveries";
            EXPECT_TRUE(k < done || (s.adp_armed && s.adp_deadline == ends))
                << "X2 a discovery left for a later call keeps its deadline";
        }
        EXPECT_TRUE(fk.count(Call::TIMER) == 1u && fk.armed[0] && (done == kSinks || fk.at[0] == ends))
            << "X2 the port gets the same past deadline again while discoveries are left";
    }
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, ASinksDiscoveryEndsBeforeItsOlderProbe) {
    const std::uint32_t start = fk.now;
    bind(1);
    available();
    fk.now = start + 100u;
    bind(0, kTkB);
    fk.now = start + spec::VALID_TIME_UNIT_MS;
    ASSERT_TRUE(a.sinks[1].timer_deadline == start + spec::TMR_NO_RESP_MS && a.sinks[1].adp_deadline == fk.now &&
                a.sinks[0].timer_deadline == start + 100u + spec::TMR_NO_RESP_MS)
        << "X3 sink 1's probe is the oldest, then sink 0's, then sink 1's discovery";
    call();
    EXPECT_TRUE(a.sinks[1].state == ACMP_PRB_W_AVAIL && !a.sinks[1].discovered && a.sinks[1].timer == ACMP_TIMER_NONE)
        << "X3 the sink with the oldest timer is served first, and its discovery before its probe";
    if (a.sinks[0].state == ACMP_PRB_W_RESP) {
        EXPECT_TRUE(fk.sent.empty()) << "X3 no probe goes to a talker whose discovery ended";
        call();
    }
    EXPECT_TRUE(fk.sent.size() == 1u && probed(0) == 0u && a.sinks[0].state == ACMP_PRB_W_RESP2)
        << "X3 the other sink's retry is the only probe";
}

// REQ: ACMP-15, ACMP-05
TEST_F(AcmpExpiry, ASecondExpiryOfTheSameSinkCounts) {
    bind(0);
    available(kTkA, 10u);
    answer(0, spec::STATUS_TALKER_DEST_MAC_FAIL);
    const std::uint32_t retry = a.sinks[0].timer_deadline;
    fk.now = retry - spec::TMR_NO_RESP_MS + 1u;
    bind(1);
    ASSERT_TRUE(a.sinks[0].state == ACMP_PRB_W_RETRY && a.sinks[0].discovered && a.sinks[1].timer_deadline == retry + 1u)
        << "X4 sink 0's TMR_RETRY is due 1 ms before sink 1's probe";
    a.rng = state_drawing(0u);
    a.seeded = true;
    fk.now = retry + 5u;
    unsigned probes = 0;
    for (unsigned left = 3u; left != 0u;) {
        call();
        left -= served_of(left);
        probes += static_cast<unsigned>(fk.sent.size());
        EXPECT_EQ(a.sinks[0].state, left != 0u ? ACMP_PRB_W_DELAY : ACMP_PRB_W_RESP)
            << "X4 a delay of 0 ms drawn in a call is an expiry of its own, behind the older one";
        EXPECT_EQ(a.sinks[1].state, left <= 1u ? ACMP_PRB_W_RESP2 : ACMP_PRB_W_RESP) << "X4 the older probe leaves first";
    }
    EXPECT_EQ(probes, 2u) << "X4 both sinks probe once";
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, HeldProbesCountAndNeverShutOutATimeout) {
    bind(7);
    fk.now += spec::TMR_NO_RESP_MS;
    call();
    ASSERT_EQ(a.sinks[7].state, ACMP_PRB_W_RESP2) << "X5 sink 7 waits for its second probe's answer";
    fk.now -= 1u;
    for (unsigned k = 0; k < 4u; ++k) {
        bind(k);
    }
    a.bind_waiting = true;
    fk.now += spec::TMR_NO_RESP_MS + 5u;
    unsigned calls = 0;
    for (; calls < 20u && a.sinks[7].state == ACMP_PRB_W_RESP2; ++calls, fk.now += 2u) {
        const std::uint32_t held = a.probes_held;
        const unsigned due = 4u + 1u;
        call();
        EXPECT_TRUE(calls != 0u || a.probes_held - held == std::min(served_of(due), 4u))
            << "X5 a probe that is held again counts as an expiry served";
        EXPECT_TRUE(fk.sent.empty()) << "X5 a held probe does not leave while a BIND_RX waits";
    }
    EXPECT_TRUE(a.sinks[7].state == ACMP_PRB_W_RETRY && calls == due_calls(5u))
        << "X5 the timeout behind four held probes is served after them, not shut out";
}

// REQ: ACMP-15
TEST_F(AcmpExpiry, AnotherInterfacesTimersAreNeitherServedNorCounted) {
    bind(kOther);
    fk.now += 1u;
    for (unsigned k = 0; k < kSinks; ++k) {
        bind(k);
    }
    fk.now += spec::TMR_NO_RESP_MS;
    const std::uint32_t other = a.sinks[kOther].timer_deadline;
    call();
    EXPECT_TRUE(fk.sent.size() == served_of(kSinks) && probed(0) == 0u)
        << "X6 the other interface's older timer takes no place in the call";
    EXPECT_TRUE(a.sinks[kOther].state == ACMP_PRB_W_RESP && a.sinks[kOther].timer_deadline == other && fk.at[1] == other)
        << "X6 the other interface's timer is untouched";
    call(1u);
    EXPECT_TRUE(fk.sent.size() == 1u && fk.sent[0].interface == 1u && probed(0) == kOther)
        << "X6 the other interface's own call serves it";
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, AProbeDueBeforeItsSinksDiscoveryLeavesTheDiscoveryAcrossTheClockWrap) {
    fk.now = 0u - 1000u;
    bind(0);
    available();
    const std::uint32_t ends = a.sinks[0].adp_deadline;
    ASSERT_EQ(ends, 1000u) << "X9 the discovery ends behind the wrap";
    fk.now = a.sinks[0].timer_deadline;
    call();
    EXPECT_TRUE(fk.sent.size() == 1u && a.sinks[0].discovered && a.sinks[0].adp_deadline == ends)
        << "X9 the probe leaves in front of the wrap, and the discovery stays until its own deadline";
}

// REQ: ACMP-15
TEST_F(AcmpExpiry, ATimerThatFallsDueDuringTheCallIsServedInIt) {
    bind(0);
    fk.now += 3u;
    bind(1);
    fk.now = a.sinks[0].timer_deadline;
    fk.send_ms = 5u;
    call();
    EXPECT_EQ(fk.sent.size(), served_of(2u)) << "X8 the clock is read again for each expiry: sink 1's falls due in the call";
}

// REQ: ACMP-15
TEST_F(AcmpExpiry, WithTheClockHeldEveryBoundEndsInTheSameFramesAndStates) {
    const std::uint32_t start = fk.now;
    a.rng = state_drawing(300u);
    a.seeded = true;
    bind(4);
    answer(4);
    fk.now = start + spec::TMR_NO_TK_MS + 100u - spec::TMR_RETRY_MS;
    bind(3);
    available(kTkA, 10u);
    answer(3, spec::STATUS_TALKER_DEST_MAC_FAIL);
    fk.now = start + spec::TMR_NO_TK_MS + 50u - spec::VALID_TIME_UNIT_MS;
    bind(1, kTkB);
    available(kTkB);
    answer(1);
    fk.now = start + spec::TMR_NO_TK_MS + 100u - 2u * spec::TMR_NO_RESP_MS;
    bind(2, kTkB);
    fk.now += spec::TMR_NO_RESP_MS;
    acmp_timer_expired(&a, 0);
    ASSERT_EQ(a.sinks[2].state, ACMP_PRB_W_RESP2) << "X7 sink 2 has sent its second probe";
    fk.now += 2u;
    bind(6, kTkB);
    fk.now += 1u;
    bind(5, kTkB);
    fk.now += spec::TMR_NO_RESP_MS + 7u;
    fk.clear();
    unsigned calls = 0;
    for (; calls < 20u && fk.armed[0] && static_cast<std::int32_t>(fk.now - fk.at[0]) >= 0; ++calls) {
        acmp_timer_expired(&a, 0);
    }
    EXPECT_EQ(calls, due_calls(6u)) << "X7 a TMR_NO_TK, a discovery, a TMR_RETRY and three TMR_NO_RESP are six expiries";
    std::vector<unsigned> frames;
    for (const Sent& s : fk.sent) {
        frames.push_back(read(s.bytes.data()).listener_uid);
    }
    std::vector<unsigned> states;
    for (unsigned k = 0; k < kSinks; ++k) {
        states.push_back(a.sinks[k].state);
    }
    EXPECT_EQ(frames, (std::vector<unsigned>{6u, 5u})) << "X7 the probes, in the order their timers fell due";
    EXPECT_EQ(states, (std::vector<unsigned>{ACMP_UNBOUND, ACMP_SETTLED_NO_RSV, ACMP_PRB_W_RETRY, ACMP_PRB_W_DELAY,
                                             ACMP_PRB_W_DELAY, ACMP_PRB_W_RESP2, ACMP_PRB_W_RESP2, ACMP_UNBOUND}))
        << "X7 each sink's state";
    EXPECT_TRUE(!a.sinks[1].discovered && a.sinks[4].timer_deadline == fk.now + 300u &&
                a.sinks[3].timer_deadline == fk.now + a.last_draw_ms && a.draws == 2u)
        << "X7 the delays are drawn in the order the timers fell due";
}

}
