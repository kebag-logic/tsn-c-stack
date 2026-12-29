// SPDX-FileCopyrightText: 2026 Kebag Logic
// SPDX-License-Identifier: MIT
#include <gtest/gtest.h>
#include <csignal>
#include <cstdlib>
#include <functional>
#include "acmp_fake.hpp"

using namespace acmp_test;

namespace {

class AcmpDebug : public ::testing::Test {
 protected:
    acmp a{};
    acmp_config cfg{};

    void SetUp() override {
        fk = Fake{};
        cfg.entity_id = kOwn;
        cfg.n_interfaces = 1;
        cfg.mac[0] = kMac0;
        cfg.n_sinks = ACMP_MAX_SINKS;
        cfg.n_sources = 1;
        ASSERT_TRUE(acmp_init(&a, &cfg, &kPorts, &kEnv));
    }

    void command(std::uint8_t msg, std::uint64_t talker, std::uint64_t controller) {
        Pdu p;
        p.msg = msg;
        p.controller = controller;
        p.talker = talker;
        p.listener = kOwn;
        p.talker_uid = 1;
        p.listener_uid = 1;
        auto f = acmpdu(p);
        acmp_rx(&a, 0, f.data(), f.size());
    }

    void restore(unsigned sink, std::uint64_t talker, std::uint64_t controller) {
        std::uint8_t record[spec::BINDING_BYTES] = {0x03u};
        wire_put_be(record + 2, 1u, 2);
        wire_put_be(record + 4, talker, 8);
        wire_put_be(record + 12, controller, 8);
        ASSERT_EQ(acmp_restore_binding(&a, sink, record, sizeof record), ACMP_RESTORE_APPLIED);
    }

    static void ends(const std::function<void()>& entry) {
        std::signal(SIGABRT, SIG_DFL);
        entry();
        std::_Exit(0);
    }
};

}

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpDebug, EveryChangeOfARecordIsMarked) {
    EXPECT_EXIT(ends([&] { command(spec::MSG_BIND_RX_COMMAND, kTkA, kCtl1); }), ::testing::ExitedWithCode(0), "")
        << "a new binding is marked for its save";
    restore(1, kTkA, kCtl1);
    EXPECT_EXIT(ends([&] { command(spec::MSG_BIND_RX_COMMAND, kTkA, kCtl2); }), ::testing::ExitedWithCode(0), "")
        << "an updated binding is marked for its save";
    EXPECT_EXIT(ends([&] { command(spec::MSG_BIND_RX_COMMAND, kTkB, kCtl1); }), ::testing::ExitedWithCode(0), "")
        << "a binding to another source is marked for its save";
    EXPECT_EXIT(ends([&] { command(spec::MSG_UNBIND_RX_COMMAND, kTkA, kCtl1); }), ::testing::ExitedWithCode(0), "")
        << "a cleared binding is marked for its save";
    EXPECT_EXIT(ends([&] { acmp_set_started(&a, 1, false); }), ::testing::ExitedWithCode(0), "")
        << "a stopped stream is marked for its save";
}

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpDebug, AnUnmarkedChangeStopsTheBuild) {
    restore(1, kTkA, kCtl1);
    acmp_open(&a);
    a.sinks[1].binding.controller_entity_id ^= 1u;
    EXPECT_EXIT(ends([&] { acmp_timer_expired(&a, 0); }), ::testing::KilledBySignal(SIGABRT),
                "each change of a binding record is marked")
        << "an unmarked change stops at the next completed entry";
    EXPECT_EXIT(ends([&] {
                    fk.hook_kind = Call::SEND;
                    fk.hook = [] { std::_Exit(0); };
                    command(spec::MSG_GET_RX_STATE_COMMAND, kTkA, kCtl1);
                }), ::testing::KilledBySignal(SIGABRT), "each change of a binding record is marked")
        << "an unmarked change stops before the next frame is offered";
}

// REQ: ACMP-13, ACMP-14
TEST_F(AcmpDebug, TheCheckReachesTheLastSink) {
    ASSERT_EQ(ACMP_MAX_SINKS, 33u) << "the last sink is alone in the second mark word";
    restore(32, kTkA, kCtl1);
    acmp_open(&a);
    a.sinks[32].binding.controller_entity_id ^= 1u;
    EXPECT_EXIT(ends([&] { acmp_timer_expired(&a, 0); }), ::testing::KilledBySignal(SIGABRT),
                "each change of a binding record is marked")
        << "an unmarked change of the last sink stops at the next completed entry";
}
