// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
// Milan v1.2 5.5.3.5; Milan v1.2 Table 5.26

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <ostream>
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

std::uint32_t after(std::uint32_t x) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

std::uint32_t drawn(std::uint32_t state) {
    return ((after(state) >> 16) * (spec::TMR_DELAY_MAX_MS + 1u)) >> 16;
}

std::uint32_t state_drawing(std::uint32_t ms) {
    std::uint32_t s = 1;
    while (drawn(s) != ms) {
        ++s;
    }
    return s;
}

struct Running {
    unsigned state;
    unsigned timer;
    std::uint32_t deadline;
    std::uint32_t discovery_ends;
    bool operator==(const Running&) const = default;
};

void PrintTo(const Running& r, std::ostream* os) {
    *os << "state " << r.state << " timer " << r.timer << " at " << r.deadline << " discovery " << r.discovery_ends;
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
        static_cast<void>(command(spec::MSG_BIND_RX_COMMAND, k, talker));
    }
    bool command(std::uint8_t msg, unsigned k, std::uint64_t talker = kTkA) {
        Pdu p;
        p.msg = msg;
        p.controller = kCtl1;
        p.talker = talker;
        p.listener = kOwn;
        p.talker_uid = 1u;
        p.listener_uid = static_cast<std::uint16_t>(k);
        auto f = acmpdu(p);
        return acmp_rx(&a, a.sinks[k].interface, f.data(), f.size());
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
    void available(std::uint64_t talker = kTkA, std::uint8_t valid_time = 1u, unsigned interface = 0) {
        Adp d;
        d.entity = talker;
        d.valid_time = valid_time;
        auto f = adpdu(d);
        acmp_adp_rx(&a, interface, f.data(), f.size());
    }
    void call(unsigned interface = 0) {
        fk.clear();
        acmp_timer_expired(&a, interface);
    }
    void fill() {
        fk.room = false;
        while (a.owed_count < ACMP_OWED_MAX) {
            ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
        }
    }
    void free_slot() {
        const unsigned before = a.owed_count;
        fk.room = true;
        static_cast<void>(acmp_poll(&a));
        fk.room = false;
        ASSERT_EQ(a.owed_count, before - 1u);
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
TEST_F(AcmpExpiry, AHeldProbeUsesNoneOfTheCallsExpiries) {
    bind(6);
    bind(7);
    fk.now += spec::TMR_NO_RESP_MS;
    call();
    call();
    ASSERT_TRUE(a.sinks[6].state == ACMP_PRB_W_RESP2 && a.sinks[7].state == ACMP_PRB_W_RESP2)
        << "X5 sinks 6 and 7 wait for their second probe's answer";
    fk.now -= 1u;
    for (unsigned k = 0; k < 4u; ++k) {
        bind(k);
    }
    a.bind_waiting = true;
    fk.now += spec::TMR_NO_RESP_MS + 5u;
    call();
    EXPECT_TRUE(fk.sent.empty()) << "X5 a held probe does not leave while a BIND_RX waits";
    EXPECT_EQ((a.sinks[6].state == ACMP_PRB_W_RETRY ? 1u : 0u) + (a.sinks[7].state == ACMP_PRB_W_RETRY ? 1u : 0u),
              served_of(2u))
        << "X5 the timeouts behind four held probes are served in the same call, up to its limit";
    call();
    for (unsigned calls = 0; calls < 3u; ++calls) {
        for (unsigned k = 0; k < 4u; ++k) {
            EXPECT_TRUE(a.sinks[k].probe_held && a.sinks[k].held_number == k) << "X5 a held probe keeps its number";
        }
        EXPECT_EQ(a.probes_held, 4u) << "X5 each held probe counts once, however often it is passed over";
        EXPECT_TRUE(fk.armed[0] && fk.at[0] == fk.now + 1u) << "X5 the port is asked again 1 ms on, not at once";
        ++fk.now;
        call();
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, AProbeLeftForALaterCallIsHeldWhenTheQueueIsFull) {
    for (const bool waits : {true, false}) {
        SetUp();
        const std::uint32_t start = fk.now;
        bind(0);
        bind(1);
        fk.now = start + spec::TMR_NO_RESP_MS;
        while (a.sinks[1].state != ACMP_PRB_W_RESP2) {
            call();
        }
        bind(2);
        fk.now = start + 2u * spec::TMR_NO_RESP_MS - 1u;
        fk.room = false;
        for (unsigned n = 0; n < ACMP_OWED_MAX - 1u; ++n) {
            ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0)) << "X10 one slot is left free";
        }
        ASSERT_FALSE(waits && command(spec::MSG_BIND_RX_COMMAND, 3)) << "X10 a BIND_RX waits for two free slots";
        ASSERT_EQ(a.bind_waiting, waits);
        ++fk.now;
        call();
        fk.room = waits;
        static_cast<void>(acmp_poll(&a));
        fk.room = false;
        ASSERT_TRUE(waits ? command(spec::MSG_BIND_RX_COMMAND, 3) :
                            a.owed_count == ACMP_OWED_MAX || command(spec::MSG_GET_RX_STATE_COMMAND, 0));
        ASSERT_EQ(a.owed_count, ACMP_OWED_MAX) << "X10 the queue is full before the next call";
        ++fk.now;
        for (unsigned n = 0; n < 4u; ++n) {
            call();
        }
        fk.room = true;
        std::vector<unsigned> retries;
        for (unsigned n = 0; n < 40u; ++n, ++fk.now) {
            fk.clear();
            static_cast<void>(acmp_poll(&a));
            acmp_timer_expired(&a, 0);
            for (const Sent& s : fk.sent) {
                const Pdu p = read(s.bytes.data());
                if (p.msg == spec::MSG_PROBE_TX_COMMAND && p.listener_uid == 2u) {
                    retries.push_back(p.seq);
                }
            }
        }
        EXPECT_EQ(retries, std::vector<unsigned>{a.sinks[2].probe_seq}) << "X10 sink 2's retry leaves once a slot is free";
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, ADepartedTalkersHeldProbesLeaveTheOtherSinksProbeProtected) {
    const std::uint32_t start = fk.now;
    bind(0);
    bind(1);
    available();
    bind(2, kTkB);
    fk.now = start + spec::TMR_NO_RESP_MS;
    fk.room = false;
    for (unsigned n = 0; n < ACMP_OWED_MAX - 1u; ++n) {
        ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
    }
    ASSERT_FALSE(command(spec::MSG_BIND_RX_COMMAND, 3)) << "X13 a BIND_RX waits for two free slots";
    call();
    Adp gone;
    gone.entity = kTkA;
    gone.msg = spec::ADPDU_ENTITY_DEPARTING;
    auto f = adpdu(gone);
    acmp_adp_rx(&a, 0, f.data(), f.size());
    ASSERT_TRUE(a.sinks[0].state == ACMP_PRB_W_AVAIL && a.sinks[1].state == ACMP_PRB_W_AVAIL)
        << "X13 the departure cancels the first two retries, held or not";
    fk.room = true;
    static_cast<void>(acmp_poll(&a));
    fk.room = false;
    ASSERT_TRUE(command(spec::MSG_BIND_RX_COMMAND, 3) && a.owed_count == ACMP_OWED_MAX);
    ++fk.now;
    call();
    EXPECT_TRUE(a.sinks[2].state == ACMP_PRB_W_RESP && a.sinks[2].probe_held)
        << "X13 the third retry, due while the BIND_RX waited, is held after both held ones are cancelled";
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, AQueueThatStaysFullHoldsItsProbesUntilItTakesFrames) {
    for (unsigned k = 0; k < kSinks; ++k) {
        fk.now += k == kSinks - 1u ? 1u : 0u;
        bind(k);
    }
    fk.now += spec::TMR_NO_RESP_MS - 1u;
    fk.room = false;
    for (unsigned n = 0; n < ACMP_OWED_MAX - served_of(kSinks - 1u); ++n) {
        ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
    }
    call();
    ASSERT_EQ(a.owed_count, ACMP_OWED_MAX) << "X14 the probes of the first call fill the queue";
    for (unsigned pass = 0; pass < 300u; ++pass) {
        ++fk.now;
        static_cast<void>(acmp_poll(&a));
        call();
        EXPECT_LE(a.owed_count, ACMP_OWED_MAX) << "X14 no probe is owed beyond the last slot";
    }
    for (unsigned k = 0; k < kSinks; ++k) {
        const acmp_sink& s = a.sinks[k];
        EXPECT_TRUE(s.acmp_status == spec::STATUS_SUCCESS && (s.state == ACMP_PRB_W_RESP2 ? s.timer_held :
                                                             s.state == ACMP_PRB_W_RESP && s.probe_held))
            << "X14 while the queue is full each retry is owed or held, and no timeout is reported";
    }
    fk.room = true;
    unsigned probes = 0;
    unsigned passes = 0;
    for (; passes < 60u && (a.owed_count != 0u || probes < kSinks); ++passes) {
        ++fk.now;
        fk.clear();
        static_cast<void>(acmp_poll(&a));
        for (const Sent& s : fk.sent) {
            probes += read(s.bytes.data()).msg == spec::MSG_PROBE_TX_COMMAND ? 1u : 0u;
        }
        call();
        for (const Sent& s : fk.sent) {
            probes += read(s.bytes.data()).msg == spec::MSG_PROBE_TX_COMMAND ? 1u : 0u;
        }
    }
    EXPECT_LE(passes, ACMP_OWED_MAX + kSinks + due_calls(kSinks))
        << "X14 once the egress takes frames the held probes leave one a pass";
    EXPECT_EQ(probes, kSinks) << "X14 every owed and every held probe leaves once";
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, ASinksDiscoveryAndItsTimerDueTogetherAreTwo) {
    for (unsigned k = 0; k < kSinks; ++k) {
        bind(k);
        answer(k);
    }
    const std::uint32_t end = a.sinks[0].timer_deadline;
    fk.now = end - spec::VALID_TIME_UNIT_MS;
    available();
    fk.now = end;
    call();
    unsigned served = 0;
    for (unsigned k = 0; k < kSinks; ++k) {
        served += a.sinks[k].discovered ? 0u : 1u;
        served += a.sinks[k].state == ACMP_SETTLED_NO_RSV ? 0u : 1u;
    }
    EXPECT_EQ(served, served_of(2u * kSinks)) << "X15 a sink's discovery and its TMR_NO_TK are two expiries";
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, ADiscoveryAndAnotherSinksTimerLeaveInTheOrderTheyFellDue) {
    for (const bool discoveries_first : {true, false}) {
        SetUp();
        for (unsigned k = 4; k < kSinks; ++k) {
            bind(k, kTkB);
            answer(k);
        }
        available(kTkB);
        const std::uint32_t ends = a.sinks[4].adp_deadline;
        fk.now = discoveries_first ? ends + 50u - spec::TMR_NO_RESP_MS : ends - 50u - spec::TMR_NO_RESP_MS;
        for (unsigned k = 0; k < 4u; ++k) {
            bind(k);
        }
        fk.now = ends + 60u;
        for (unsigned left = kSinks; left != 0u;) {
            call();
            left -= served_of(left);
            unsigned aged = 0;
            unsigned retried = 0;
            for (unsigned k = 0; k < 4u; ++k) {
                aged += a.sinks[4u + k].discovered ? 0u : 1u;
                retried += a.sinks[k].state == ACMP_PRB_W_RESP2 ? 1u : 0u;
            }
            const unsigned done = kSinks - left;
            EXPECT_EQ(discoveries_first ? aged : retried, std::min(done, 4u))
                << "X16 the kind that fell due first is served first";
            EXPECT_EQ(discoveries_first ? retried : aged, done - std::min(done, 4u)) << "X16 the other kind follows it";
        }
    }
}

// REQ: ACMP-15
TEST_F(AcmpExpiry, EveryConfiguredSinkIsServedInDeadlineOrderAcrossTheClockWrap) {
    cfg.n_sinks = ACMP_MAX_SINKS;
    std::fill(std::begin(cfg.sink_interface), std::end(cfg.sink_interface), std::uint8_t{0});
    ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
    const std::uint32_t first = 0u - ACMP_MAX_SINKS / 4u;
    std::vector<unsigned> order;
    for (unsigned at = 0; at <= ACMP_MAX_SINKS / 2u; ++at) {
        fk.now = first + at - spec::TMR_NO_RESP_MS;
        for (unsigned k = 0; k < ACMP_MAX_SINKS; ++k) {
            if ((ACMP_MAX_SINKS - 1u - k) / 2u == at) {
                bind(k);
                order.push_back(k);
            }
        }
    }
    ASSERT_EQ(order.size(), ACMP_MAX_SINKS) << "X11 every sink is bound, the last ones first and two at a time";
    fk.now = first + ACMP_MAX_SINKS;
    std::vector<unsigned> served;
    for (unsigned calls = 0; calls < due_calls(ACMP_MAX_SINKS); ++calls) {
        call();
        for (unsigned n = 0; n < fk.sent.size(); ++n) {
            served.push_back(probed(n));
        }
        const std::uint32_t next = served.size() < order.size() ? a.sinks[order[served.size()]].timer_deadline :
                                                                  fk.now + spec::TMR_NO_RESP_MS;
        EXPECT_EQ(fk.at[0], next) << "X11 the port gets the oldest deadline left";
    }
    EXPECT_EQ(served, order) << "X11 every configured sink probes, in the order the timers fell due";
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
        << "X6 the other interface's older timer, not held, takes no place in the call";
    EXPECT_TRUE(a.sinks[kOther].state == ACMP_PRB_W_RESP && a.sinks[kOther].timer_deadline == other && fk.at[1] == other)
        << "X6 the other interface's timer is untouched";
    call(1u);
    EXPECT_TRUE(fk.sent.size() == 1u && fk.sent[0].interface == 1u && probed(0) == kOther)
        << "X6 the other interface's own call serves it";
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, AFullQueueHoldsTheProbeOfEitherInterface) {
    for (unsigned k = 0; k < kSinks; ++k) {
        bind(k);
    }
    bind(kOther);
    fk.now += spec::TMR_NO_RESP_MS;
    fk.room = false;
    call();
    while (a.owed_count < ACMP_OWED_MAX) {
        ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
    }
    call(1u);
    EXPECT_TRUE(a.probes_held == 1u && a.sinks[kOther].probe_held && a.sinks[kOther].state == ACMP_PRB_W_RESP)
        << "X12 a probe that finds the queue full is held, whichever interface filled it and whatever timers it left";
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, AFullQueueHoldsTheProbeBesideOneLeftOnTheOtherInterface) {
    for (const unsigned left : {0u, 1u}) {
        SetUp();
        for (unsigned k = 0; k < cfg.n_sinks; ++k) {
            cfg.sink_interface[k] = k >= 1u && k <= 3u ? left : 1u - left;
        }
        ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
        const std::uint32_t start = fk.now;
        bind(1);
        bind(2);
        fk.now = start + spec::TMR_NO_RESP_MS;
        while (a.sinks[2].state != ACMP_PRB_W_RESP2) {
            call(left);
        }
        bind(3);
        ++fk.now;
        bind(0);
        fk.now = start + 2u * spec::TMR_NO_RESP_MS - 1u;
        fk.room = false;
        for (unsigned n = 0; n < ACMP_OWED_MAX - 1u; ++n) {
            ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
        }
        ASSERT_FALSE(command(spec::MSG_BIND_RX_COMMAND, 4)) << "X20 a BIND_RX waits for two free slots";
        ++fk.now;
        call(left);
        fk.room = true;
        static_cast<void>(acmp_poll(&a));
        fk.room = false;
        ASSERT_TRUE(command(spec::MSG_BIND_RX_COMMAND, 4));
        ASSERT_EQ(a.owed_count, ACMP_OWED_MAX) << "X20 the queue is full before the other interface's call";
        ++fk.now;
        call(1u - left);
        EXPECT_TRUE(a.sinks[0].probe_held)
            << "X20 interface " << 1u - left << "'s probe is held while the queue is full, not lost";
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, AFirstProbeLeftForALaterCallIsHeldWhenTheQueueIsFull) {
    for (unsigned k = 0; k < kSinks; ++k) {
        bind(k);
    }
    for (const std::uint32_t wait : {spec::TMR_NO_RESP_MS, spec::TMR_NO_RESP_MS, spec::TMR_RETRY_MS}) {
        fk.now += wait;
        for (unsigned n = 0; n < kSinks; ++n) {
            call();
        }
    }
    available();
    for (unsigned k = 0; k < kSinks; ++k) {
        ASSERT_EQ(a.sinks[k].timer, ACMP_TIMER_DELAY) << "X21 every sink waits its TMR_DELAY";
    }
    fk.now += spec::TMR_DELAY_MAX_MS;
    fk.room = false;
    for (unsigned n = 0; n < ACMP_OWED_MAX - served_of(kSinks); ++n) {
        ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0));
    }
    call();
    ASSERT_EQ(a.owed_count, ACMP_OWED_MAX);
    ++fk.now;
    call();
    EXPECT_EQ(a.owed_count, ACMP_OWED_MAX) << "X21 a first probe that finds the queue full is not owed";
    for (unsigned k = 0; k < kSinks; ++k) {
        const acmp_sink& s = a.sinks[k];
        EXPECT_TRUE(s.state == ACMP_PRB_W_RESP ? s.timer_held : s.state == ACMP_PRB_W_DELAY && s.timer == ACMP_TIMER_DELAY)
            << "X21 a first probe is owed, or waits in its delay for a free slot";
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, ARetryDueBehindTheLastFreeSlotLeavesOnceAndItsSinkSettles) {
    constexpr unsigned kLate = kSinks - 1u;
    for (const bool two_interfaces : {true, false}) {
        for (const std::uint32_t start : {1000u, 0u - spec::TMR_NO_RESP_MS - 2u}) {
            SetUp();
            cfg.n_interfaces = two_interfaces ? 2u : 1u;
            cfg.sink_interface[kLate] = two_interfaces ? 1u : 0u;
            cfg.sink_interface[kOther] = cfg.sink_interface[kLate];
            ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
            fk.now = start;
            for (unsigned k = 0; k < kLate; ++k) {
                bind(k);
            }
            const std::uint32_t shut = two_interfaces ? 3u : 4u;
            fk.now = start + shut;
            bind(kLate);
            fk.clear();
            std::array<unsigned, kSinks> retries{};
            for (std::uint32_t t = 0; t < 40u; ++t) {
                fk.now = start + spec::TMR_NO_RESP_MS + t;
                fk.room = t == 0u || t > shut;
                static_cast<void>(acmp_poll(&a));
                if (t >= 1u && t <= 3u) {
                    ASSERT_TRUE(command(spec::MSG_GET_RX_STATE_COMMAND, 0)) << "X23 a command takes a slot of the shut queue";
                }
                for (unsigned i = 0; i < cfg.n_interfaces; ++i) {
                    if (fk.armed[i] && static_cast<std::int32_t>(fk.now - fk.at[i]) >= 0) {
                        acmp_timer_expired(&a, i);
                    }
                }
                for (const Sent& s : fk.sent) {
                    const Pdu p = read(s.bytes.data());
                    retries[p.listener_uid] += p.msg == spec::MSG_PROBE_TX_COMMAND ? 1u : 0u;
                }
                fk.clear();
                if (retries[kLate] == 1u && a.sinks[kLate].state == ACMP_PRB_W_RESP2) {
                    answer(kLate);
                }
            }
            for (unsigned k = 0; k < kSinks; ++k) {
                EXPECT_EQ(retries[k], 1u) << "X23 each sink's retry leaves once, also the one that found no slot free";
            }
            EXPECT_TRUE(a.sinks[kLate].state == ACMP_SETTLED_NO_RSV && a.sinks[kLate].acmp_status == spec::STATUS_SUCCESS)
                << "X23 the answer to that late retry settles its sink";
        }
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, TheProbeHeldFirstTakesTheNextFreeSlotWhicheverInterfaceIsServed) {
    for (const unsigned older : {0u, 1u}) {
        for (const unsigned served : {0u, 1u}) {
            SetUp();
            const std::array<unsigned, 2> sink{0u, kOther};
            bind(0);
            bind(kOther);
            a.probes_held = UINT32_MAX;
            fk.now += spec::TMR_NO_RESP_MS;
            fill();
            call(older);
            call(1u - older);
            ++fk.now;
            call(1u - older);
            call(older);
            EXPECT_TRUE(fk.at[0] == fk.now + 1u && fk.at[1] == fk.now + 1u)
                << "X24 the port is asked again 1 ms on, on each interface";
            ASSERT_TRUE(a.sinks[0].probe_held && a.sinks[kOther].probe_held && a.probes_held == 1u)
                << "X24 the numbers of the two held probes lie on both sides of the wrap";
            ++fk.now;
            for (const unsigned next : {older, 1u - older}) {
                free_slot();
                call(served);
                EXPECT_TRUE(a.owed_count == ACMP_OWED_MAX && !a.sinks[sink[next]].probe_held && !a.timer_armed[next])
                    << "X24 the probe held first takes the slot, and its interface's timer ends";
                EXPECT_EQ(a.sinks[sink[1u - older]].probe_held, next == older) << "X24 the other one waits for the next slot";
            }
        }
    }
}

// REQ: ACMP-15, ACMP-06
TEST_F(AcmpExpiry, AHeldProbeWhoseTalkerAgedDoesNotLeaveInTheOtherInterfacesCall) {
    const std::uint32_t start = fk.now;
    bind(kOther);
    available(kTkA, 1u, 1u);
    fill();
    fk.now = start + spec::TMR_NO_RESP_MS;
    call(1u);
    const acmp_sink& s = a.sinks[kOther];
    fk.now = start + spec::VALID_TIME_UNIT_MS;
    ASSERT_TRUE(s.probe_held && s.discovered && s.adp_deadline == fk.now)
        << "X17 the retry of interface 1 is held until its talker's discovery ends";
    free_slot();
    call();
    EXPECT_TRUE(fk.sent.empty() && a.owed_count == ACMP_OWED_MAX - 1u)
        << "X17 no probe is made for a talker that aged while its probe was held";
    EXPECT_TRUE(s.state == ACMP_PRB_W_AVAIL && !s.discovered && !s.probe_held && s.timer == ACMP_TIMER_NONE)
        << "X17 the call of interface 0 ends the discovery of interface 1's sink";
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, UnderAFloodOfCommandsEverySinkProbesInItsTurn) {
    constexpr std::uint32_t kGapMs = 6000u;
    for (const unsigned sinks : {2u, 7u, 16u}) {
        for (const unsigned interfaces : {1u, 2u}) {
            for (unsigned slots = 1u; slots <= (sinks == 7u ? 2u : 1u); ++slots) {
                SetUp();
                cfg.n_interfaces = interfaces;
                cfg.n_sinks = sinks;
                for (unsigned k = 0; k < sinks; ++k) {
                    cfg.sink_interface[k] = static_cast<std::uint8_t>(k % interfaces);
                }
                ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
                for (unsigned k = 0; k < sinks; ++k) {
                    bind(k);
                }
                const std::uint32_t start = fk.now;
                std::vector<unsigned> probes(sinks);
                Adp here;
                here.valid_time = 31u;
                for (std::uint32_t t = 0; t < (2u * sinks + 1u) * kGapMs; ++t) {
                    const bool gap = t % kGapMs == 0u;
                    fk.now = start + t;
                    fk.clear();
                    fk.room = t < 100u || t >= spec::TMR_NO_RESP_MS;
                    for (unsigned n = 0; n < (gap ? slots : 1u); ++n) {
                        static_cast<void>(acmp_poll(&a));
                    }
                    if (t % 5000u == 0u) {
                        ++here.index;
                        auto f = adpdu(here);
                        for (unsigned i = 0; i < interfaces; ++i) {
                            acmp_adp_rx(&a, i, f.data(), f.size());
                        }
                    }
                    for (unsigned i = 0; i < interfaces; ++i) {
                        while (t >= 100u && (!gap || i != 0u) && command(spec::MSG_GET_RX_STATE_COMMAND, 0)) {
                        }
                        if (fk.armed[i] && static_cast<std::int32_t>(fk.now - fk.at[i]) >= 0) {
                            acmp_timer_expired(&a, i);
                        }
                    }
                    for (const Sent& s : fk.sent) {
                        const Pdu p = read(s.bytes.data());
                        probes[p.listener_uid] += t > kGapMs && p.msg == spec::MSG_PROBE_TX_COMMAND ? 1u : 0u;
                    }
                }
                const auto [least, most] = std::minmax_element(probes.begin(), probes.end());
                EXPECT_TRUE(*least != 0u && (slots != 1u || *most - *least <= 1u))
                    << "X25 " << sinks << " sinks on " << interfaces << " interfaces: " << *least << " to " << *most
                    << " probes, though commands leave " << slots << " slots free every 6 s only";
            }
        }
    }
}

// REQ: ACMP-15, ACMP-12
TEST_F(AcmpExpiry, ProbesHeldForMoreThanHalfTheClockRangeStillTakeTurns) {
    bind(0);
    bind(1);
    available();
    for (unsigned k = 0; k < 2u; ++k) {
        ASSERT_TRUE(a.sinks[k].discovered);
        a.sinks[k].adp_armed = false;
    }
    std::vector<unsigned> turns;
    for (unsigned n = 0; n < 6u; ++n) {
        fill();
        for (std::uint32_t t = 0; t < 7000u; ++t) {
            ++fk.now;
            free_slot();
            fill();
            call();
        }
        for (unsigned days = 0; days < 37u; days += 3u) {
            ASSERT_TRUE(a.sinks[0].probe_held && a.sinks[1].probe_held && fk.at[0] == fk.now + 1u)
                << "X26 both probes wait for a slot";
            fk.now += UINT32_C(1) << 28;
            call();
        }
        free_slot();
        call();
        ASSERT_EQ(a.owed_count, ACMP_OWED_MAX);
        turns.push_back(a.sinks[0].probe_held ? 1u : 0u);
        EXPECT_NE(a.sinks[0].probe_held, a.sinks[1].probe_held) << "X26 one probe takes the slot";
    }
    EXPECT_EQ(turns, (std::vector<unsigned>{0u, 1u, 0u, 1u, 0u, 1u})) << "X26 one free slot every 40 days goes to each in turn";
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
    const std::uint32_t first_draw = state_drawing(300u);
    a.rng = first_draw;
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
    std::vector<std::array<std::uint8_t, spec::FRAME_BYTES>> expected;
    bind(6, kTkB);
    expected.push_back(fk.sent.back().bytes);
    fk.now += 1u;
    bind(5, kTkB);
    expected.push_back(fk.sent.back().bytes);
    fk.now += spec::TMR_NO_RESP_MS + 7u;
    fk.clear();
    unsigned calls = 0;
    for (; calls < 20u && fk.armed[0] && static_cast<std::int32_t>(fk.now - fk.at[0]) >= 0; ++calls) {
        acmp_timer_expired(&a, 0);
    }
    EXPECT_EQ(calls, due_calls(6u)) << "X7 a TMR_NO_TK, a discovery, a TMR_RETRY and three TMR_NO_RESP are six expiries";
    std::vector<std::array<std::uint8_t, spec::FRAME_BYTES>> frames;
    for (const Sent& s : fk.sent) {
        EXPECT_EQ(s.interface, 0u) << "X7 each probe leaves on its sink's interface";
        frames.push_back(s.bytes);
    }
    EXPECT_EQ(frames, expected) << "X7 the two retries repeat their probes octet by octet, in the order they fell due";
    std::vector<Running> running;
    for (unsigned k = 0; k < kSinks; ++k) {
        const acmp_sink& s = a.sinks[k];
        running.push_back({s.state, s.timer, s.timer == ACMP_TIMER_NONE ? 0u : s.timer_deadline,
                           s.adp_armed ? s.adp_deadline : 0u});
    }
    const std::uint32_t tk_b = start + spec::TMR_NO_TK_MS + 50u - spec::VALID_TIME_UNIT_MS;
    const std::uint32_t tk_a_ends = start + spec::TMR_NO_TK_MS + 100u - spec::TMR_RETRY_MS + 10u * spec::VALID_TIME_UNIT_MS;
    const Running unbound{ACMP_UNBOUND, ACMP_TIMER_NONE, 0u, 0u};
    const Running repeated{ACMP_PRB_W_RESP2, ACMP_TIMER_NO_RESP, fk.now + spec::TMR_NO_RESP_MS, 0u};
    EXPECT_EQ(running, (std::vector<Running>{
                           unbound,
                           {ACMP_SETTLED_NO_RSV, ACMP_TIMER_NO_TK, tk_b + spec::TMR_NO_TK_MS, 0u},
                           {ACMP_PRB_W_RETRY, ACMP_TIMER_RETRY, fk.now + spec::TMR_RETRY_MS, 0u},
                           {ACMP_PRB_W_DELAY, ACMP_TIMER_DELAY, fk.now + drawn(after(first_draw)), tk_a_ends},
                           {ACMP_PRB_W_DELAY, ACMP_TIMER_DELAY, fk.now + 300u, tk_a_ends},
                           repeated, repeated, unbound}))
        << "X7 each sink's state, connection timer and discovery deadline, the delays drawn in the order due";
    EXPECT_EQ(fk.at[0], fk.now + drawn(after(first_draw))) << "X7 the port holds the earliest of them";
}

}
