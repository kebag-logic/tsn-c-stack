// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
// Milan v1.2 5.5.3.5.3; Milan v1.2 5.5.3.5.5

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <random>

#include "acmp.h"
#include "acmp_fake.hpp"

using namespace acmp_test;

extern "C" void ctrl_reentry_assert(const char* module) {
    static_cast<void>(module);
}

namespace {

using Record = std::array<std::uint8_t, spec::BINDING_BYTES>;

class AcmpSaved : public ::testing::Test {
 protected:
    void SetUp() override {
        fk = Fake{};
        cfg = acmp_config{};
        cfg.entity_id = kOwn;
        cfg.n_interfaces = 2;
        cfg.mac[0] = kMac0;
        cfg.mac[1] = kMac1;
        cfg.n_sinks = ACMP_MAX_SINKS;
        for (unsigned k = 0; k < ACMP_MAX_SINKS; ++k) {
            cfg.sink_interface[k] = static_cast<std::uint8_t>(k % 2u);
        }
        ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
    }

    void command(std::uint8_t msg, unsigned sink, unsigned interface, std::uint64_t controller = kCtl1) {
        Pdu p;
        p.msg = msg;
        p.controller = controller;
        p.talker = kTkA;
        p.listener = kOwn;
        p.talker_uid = 0x0102u;
        p.listener_uid = static_cast<std::uint16_t>(sink);
        auto f = acmpdu(p);
        static_cast<void>(acmp_rx(&a, interface, f.data(), f.size()));
    }

    static Record bound(std::uint64_t controller) {
        Record r{};
        r[0] = 0x03u;
        wire_put_be(r.data() + 2, 0x0102u, 2);
        wire_put_be(r.data() + 4, kTkA, 8);
        wire_put_be(r.data() + 12, controller, 8);
        return r;
    }

    bool saved_once_before_the_first_frame(unsigned sink, const Record& record) const {
        const int at = fk.position(Call::PERSIST);
        return fk.count(Call::PERSIST) == 1u && at < fk.position(Call::SEND) &&
               fk.calls[static_cast<std::size_t>(at)].index == sink &&
               std::equal(record.begin(), record.end(), a.sinks[sink].saved);
    }

    void spoil(unsigned sink) { a.sinks[sink].saved[1] ^= 0xFFu; }

    acmp a{};
    acmp_config cfg{};
};

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpSaved, EachSinksBindingIsSavedFromEitherInterface) {
    ASSERT_EQ(ACMP_DIRTY_WORDS, 3u) << "S1 the binary builds 65 sinks: the last is alone in the third mark word";
    for (unsigned k = 0; k < ACMP_MAX_SINKS; ++k) {
        for (unsigned interface = 0; interface < 2u; ++interface) {
            fk.clear();
            command(spec::MSG_BIND_RX_COMMAND, k, interface);
            EXPECT_TRUE(saved_once_before_the_first_frame(k, bound(kCtl1)))
                << "S1 a new binding is saved once, for its sink, before its response, whatever interface it arrives on";
            fk.clear();
            command(spec::MSG_BIND_RX_COMMAND, k, interface, kCtl2);
            EXPECT_TRUE(saved_once_before_the_first_frame(k, bound(kCtl2)))
                << "S1 an updated binding is saved once, for its sink, before its response, whatever interface it arrives on";
            fk.clear();
            command(spec::MSG_UNBIND_RX_COMMAND, k, interface);
            EXPECT_TRUE(saved_once_before_the_first_frame(k, Record{}))
                << "S1 a cleared binding is saved once, for its sink, before its response, whatever interface it arrives on";
        }
    }
}

// REQ: ACMP-13
TEST_F(AcmpSaved, AnExpiryDoesNotCompareTheRecordsOfTheSinksItSendsFor) {
    for (unsigned k = 0; k < 8u; ++k) {
        command(spec::MSG_BIND_RX_COMMAND, k, 0);
    }
    const auto due = [&] {
        for (unsigned k = 0; k < 8u; ++k) {
            spoil(k);
        }
        fk.now = a.sinks[7].timer_deadline;
        fk.clear();
        for (unsigned n = 0; n < 8u; ++n) {
            acmp_timer_expired(&a, n % 2u);
        }
        for (unsigned k = 0; k < 8u; ++k) {
            spoil(k);
        }
    };
    due();
    EXPECT_TRUE(fk.sent.size() == 8u && fk.count(Call::PERSIST) == 0u)
        << "S2 eight retried probes, two in each call, do not compare their own sinks' records: a spoiled one would be saved";
    for (unsigned k = 0; k < 8u; ++k) {
        a.sinks[k].timer = ACMP_TIMER_DELAY;
        a.sinks[k].state = ACMP_PRB_W_DELAY;
    }
    due();
    EXPECT_TRUE(fk.sent.size() == 8u && fk.count(Call::PERSIST) == 0u)
        << "S2 eight delayed probes, two in each call, do not compare their own sinks' records: a spoiled one would be saved";
}

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpSaved, ABindDoesNotCompareItsRecordAgainAfterItsResponse) {
    fk.hook = [&] { spoil(0); };
    command(spec::MSG_BIND_RX_COMMAND, 0, 0);
    EXPECT_TRUE(fk.sent.size() == 2u && fk.count(Call::PERSIST) == 1u)
        << "S3 the probe and the completion do not compare the record again: spoiled at the response, it would be saved twice";
}

constexpr unsigned kNone = ACMP_MAX_SINKS;
constexpr unsigned kReservedOctet = 1u;
constexpr std::uint64_t kHighBit = 1ull << 63;
constexpr std::uint64_t kTalker = 0xD1C2B3A495867768ull;
constexpr std::uint64_t kController = 0xE9DACBBCAD9E8F70ull;
constexpr std::uint16_t kTalkerUid = 0x9A5Bu;

class AcmpSavedWalk : public AcmpSaved {
 protected:
    void start(std::uint32_t seed) {
        SetUp();
        ports = kPorts;
        ports.ctx = this;
        ports.send = [](void* ctx, unsigned interface, const std::uint8_t* frame, std::size_t len) {
            auto& walk = *static_cast<AcmpSavedWalk*>(ctx);
            walk.judge();
            walk.spoil_all_but(kNone);
            ++(fk.room ? walk.sent : walk.blocked);
            return f_send(nullptr, interface, frame, len);
        };
        env = kEnv;
        env.ctx = this;
        env.persist = [](void* ctx, unsigned sink) { static_cast<AcmpSavedWalk*>(ctx)->save(sink); };
        ASSERT_TRUE(acmp_init(&a, &cfg, &ports, &env));
        store.fill(Record{});
        expected = store;
        rng.seed(seed);
        lost = unchanged = kNone;
    }

    static Record packed(bool started, bool streaming_wait, std::uint16_t uid, std::uint64_t talker,
                         std::uint64_t controller) {
        Record r{};
        r[0] = static_cast<std::uint8_t>(0x01u | (started ? 0x02u : 0u) | (streaming_wait ? 0x04u : 0u));
        for (unsigned i = 0; i < 8u; ++i) {
            r[4u + i] = static_cast<std::uint8_t>(talker >> (56u - 8u * i));
            r[12u + i] = static_cast<std::uint8_t>(controller >> (56u - 8u * i));
        }
        r[2] = static_cast<std::uint8_t>(uid >> 8);
        r[3] = static_cast<std::uint8_t>(uid);
        return r;
    }

    void judge() {
        for (unsigned k = 0; k < ACMP_MAX_SINKS && lost == kNone; ++k) {
            lost = store[k] == expected[k] ? kNone : k;
        }
    }

    void save(unsigned sink) {
        Record latched{};
        static_cast<void>(acmp_binding_latch(&a, sink, latched.data()));
        if (latched == store[sink]) {
            unchanged = sink;
        }
        store[sink] = latched;
        ++saves;
    }

    void spoil_all_but(unsigned named) {
        for (unsigned k = 0; k < ACMP_MAX_SINKS && spoiling; ++k) {
            if (k != named) {
                a.sinks[k].saved[kReservedOctet] = 0xFFu;
            }
        }
    }

    template <typename F>
    void entry(unsigned named, F call) {
        spoil_all_but(named);
        call();
        for (unsigned k = 0; k < ACMP_MAX_SINKS && spoiling; ++k) {
            a.sinks[k].saved[kReservedOctet] = 0u;
        }
        judge();
        fk.clear();
    }

    unsigned below(unsigned n) { return static_cast<unsigned>(rng() % n); }

    unsigned any_sink() {
        constexpr unsigned edges[] = {31u, 32u, 63u, 64u};
        return below(3u) == 0u ? edges[below(4u)] : below(ACMP_MAX_SINKS);
    }

    std::uint64_t any_talker() {
        constexpr std::uint64_t talkers[] = {kTalker, kTalker ^ kHighBit, kTalker ^ 1u};
        return talkers[below(3u)];
    }

    std::uint64_t any_controller() {
        constexpr std::uint64_t controllers[] = {kController, kController ^ kHighBit, kController ^ 1u};
        return controllers[below(3u)];
    }

    std::uint16_t any_uid() {
        constexpr std::uint16_t uids[] = {kTalkerUid, kTalkerUid ^ 0x8000u, kTalkerUid ^ 1u};
        return uids[below(3u)];
    }

    void frame(unsigned interface, const Pdu& p) {
        auto f = acmpdu(p);
        entry(kNone, [&] { static_cast<void>(acmp_rx(&a, interface, f.data(), f.size())); });
    }

    void listener_command(std::uint8_t msg) {
        Pdu p;
        p.msg = msg;
        p.controller = any_controller();
        p.talker = any_talker();
        p.talker_uid = any_uid();
        p.listener = kOwn;
        p.listener_uid = static_cast<std::uint16_t>(any_sink());
        p.flags = below(3u) == 0u ? spec::FLAG_STREAMING_WAIT : 0u;
        const unsigned k = p.listener_uid;
        const unsigned interface = below(2u);
        const Record before = expected[k];
        if (msg == spec::MSG_BIND_RX_COMMAND) {
            expected[k] = packed(p.flags == 0u, p.flags != 0u, p.talker_uid, p.talker, p.controller);
        } else if (msg == spec::MSG_UNBIND_RX_COMMAND) {
            expected[k] = Record{};
        }
        auto f = acmpdu(p);
        entry(k, [&] {
            if (!acmp_rx(&a, interface, f.data(), f.size())) {
                expected[k] = before;
            }
        });
    }

    void probe_response() {
        const unsigned k = any_sink();
        const acmp_sink& s = a.sinks[k];
        Pdu p;
        p.msg = spec::MSG_PROBE_TX_RESPONSE;
        p.status = below(4u) == 0u ? spec::STATUS_TALKER_DEST_MAC_FAIL : spec::STATUS_SUCCESS;
        p.controller = s.probe_controller;
        p.talker = s.probe_talker;
        p.talker_uid = s.probe_talker_uid;
        p.listener = kOwn;
        p.listener_uid = static_cast<std::uint16_t>(k);
        p.seq = s.probe_seq;
        p.stream_id = kSid + below(3u);
        p.dest_mac = kDa;
        frame(s.interface, p);
    }

    void talker_command() {
        Pdu p;
        p.msg = below(2u) == 0u ? spec::MSG_PROBE_TX_COMMAND : spec::MSG_GET_TX_STATE_COMMAND;
        p.talker = kOwn;
        frame(below(2u), p);
    }

    void adp() {
        Adp d;
        d.msg = below(5u) == 0u ? spec::ADPDU_ENTITY_DEPARTING : spec::ADPDU_ENTITY_AVAILABLE;
        d.entity = any_talker();
        d.valid_time = static_cast<std::uint8_t>(1u + below(4u));
        d.index = 1u + below(6u);
        auto f = adpdu(d);
        entry(kNone, [&] { acmp_adp_rx(&a, below(2u), f.data(), f.size()); });
    }

    void reservation() {
        const unsigned k = any_sink();
        const bool failed = below(2u) == 0u;
        const unsigned kind = below(3u);
        entry(kNone, [&] {
            if (kind == 0u) {
                acmp_tk_unregistered(&a, k);
            } else if (a.sinks[k].state == ACMP_SETTLED_RSV_OK) {
                acmp_tk_kind_changed(&a, k, failed);
            } else {
                acmp_tk_registered(&a, k, failed);
            }
        });
    }

    void start_or_stop() {
        const unsigned k = any_sink();
        const bool started = below(2u) == 0u;
        Record& r = expected[k];
        if (r[0] != 0u) {
            r[0] = static_cast<std::uint8_t>((r[0] & ~0x02u) | (started ? 0x02u : 0u));
        }
        entry(k, [&] { static_cast<void>(acmp_set_started(&a, k, started)); });
    }

    void restore() {
        const unsigned k = any_sink();
        Record r{};
        if (below(4u) != 0u) {
            const unsigned flags = below(4u);
            r = packed((flags & 1u) != 0u, (flags & 2u) != 0u, any_uid(), any_talker(), any_controller());
        }
        store[k] = expected[k] = r;
        entry(k, [&] { static_cast<void>(acmp_restore_binding(&a, k, r.data(), ACMP_BINDING_BYTES)); });
    }

    void step() {
        const unsigned r = below(1000u);
        if (r < 240u) {
            listener_command(spec::MSG_BIND_RX_COMMAND);
        } else if (r < 320u) {
            listener_command(spec::MSG_UNBIND_RX_COMMAND);
        } else if (r < 340u) {
            listener_command(spec::MSG_GET_RX_STATE_COMMAND);
        } else if (r < 460u) {
            probe_response();
        } else if (r < 490u) {
            talker_command();
        } else if (r < 570u) {
            adp();
        } else if (r < 690u) {
            fk.now += below(5u) == 0u ? below(12000u) : below(300u);
            entry(kNone, [&] { acmp_timer_expired(&a, below(2u)); });
        } else if (r < 750u) {
            reservation();
        } else if (r < 830u) {
            start_or_stop();
        } else if (r < 930u) {
            entry(kNone, [&] { static_cast<void>(acmp_poll(&a)); });
        } else if (r < 970u) {
            fk.room = below(3u) != 0u;
        } else if (r < 985u) {
            restore();
        } else if (r < 998u) {
            entry(kNone, [&] { acmp_open(&a); });
        } else {
            store.fill(Record{});
            expected = store;
            entry(kNone, [&] { acmp_restore_rollback(&a); });
        }
    }

    acmp_ports ports{};
    acmp_env env{};
    bool spoiling = false;
    std::array<Record, ACMP_MAX_SINKS> store{};
    std::array<Record, ACMP_MAX_SINKS> expected{};
    std::mt19937 rng;
    unsigned lost = kNone;
    unsigned unchanged = kNone;
    unsigned saves = 0;
    unsigned sent = 0;
    unsigned blocked = 0;
};

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpSavedWalk, TheStoreHoldsEveryRecordBeforeEachFrameAndAfterEachCall) {
    for (std::uint32_t seed = 1; seed <= 5u; ++seed) {
        start(seed);
        for (unsigned n = 0; n < 60000u; ++n) {
            step();
            ASSERT_EQ(lost, kNone) << "S4 every changed record is saved before the next frame and by return: seed " << seed
                                   << ", step " << n;
            ASSERT_EQ(unchanged, kNone) << "S4 an unchanged record is never saved: seed " << seed << ", step " << n;
        }
    }
    EXPECT_TRUE(saves != 0u && sent != 0u && blocked != 0u)
        << "S4 the random calls save records, send frames and find the transmitter full";
}

// REQ: ACMP-13
TEST_F(AcmpSavedWalk, ASpoiledRecordIsNotSavedByACallThatDoesNotNameItsSink) {
    spoiling = true;
    start(1);
    for (unsigned n = 0; n < 60000u; ++n) {
        step();
        ASSERT_EQ(unchanged, kNone) << "S5 a spoiled record is saved by no call for another sink, and not after a frame: step "
                                    << n;
    }
}

}
