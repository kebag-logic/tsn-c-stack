// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
// Milan v1.2 5.5.3.5.3; Milan v1.2 5.5.3.5.5

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>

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
TEST_F(AcmpSaved, AnExpiryThatSendsComparesNoRecord) {
    for (unsigned k = 0; k < 8u; ++k) {
        command(spec::MSG_BIND_RX_COMMAND, k, 0);
    }
    const auto due = [&] {
        for (unsigned k = 0; k < 8u; ++k) {
            spoil(k);
        }
        fk.now = a.sinks[7].timer_deadline;
        fk.clear();
        acmp_timer_expired(&a, 0);
        acmp_timer_expired(&a, 1);
        for (unsigned k = 0; k < 8u; ++k) {
            spoil(k);
        }
    };
    due();
    EXPECT_TRUE(fk.sent.size() == 8u && fk.count(Call::PERSIST) == 0u)
        << "S2 eight retried probes compare no record: a spoiled one would be saved again";
    for (unsigned k = 0; k < 8u; ++k) {
        a.sinks[k].timer = ACMP_TIMER_DELAY;
        a.sinks[k].state = ACMP_PRB_W_DELAY;
    }
    due();
    EXPECT_TRUE(fk.sent.size() == 8u && fk.count(Call::PERSIST) == 0u)
        << "S2 eight delayed probes compare no record: a spoiled one would be saved again";
}

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpSaved, ABindThatProbesComparesItsRecordOnce) {
    fk.hook = [&] { spoil(0); };
    command(spec::MSG_BIND_RX_COMMAND, 0, 0);
    EXPECT_TRUE(fk.sent.size() == 2u && fk.count(Call::PERSIST) == 1u)
        << "S3 the response, the probe and the completion compare the record once: a spoiled one would be saved again";
}

}
