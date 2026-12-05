/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net/lora/lora_link.h"

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "support/fake_radio_bus.h"

using namespace battleship::net::lora;
using battleship::net::lora::testing::FakeBusConfig;
using battleship::net::lora::testing::FakeRadio;
using battleship::net::lora::testing::FakeRadioBus;

namespace {

constexpr std::uint64_t kStep = 5;

struct Node {
    FakeRadio& radio;
    LoRaLink link;
    Node(FakeRadioBus& bus, std::uint32_t seed, std::int16_t rssi = -60)
        : radio(bus.add_radio(rssi)), link(radio, TxPolicy{}, seed) {}
};

// Advance the bus and all links in 5 ms steps from `from` to `to` (inclusive).
void run(FakeRadioBus& bus, std::vector<LoRaLink*> links, std::uint64_t from, std::uint64_t to) {
    for (std::uint64_t t = from; t <= to; t += kStep) {
        bus.advance_to(t);
        for (auto* l : links) l->poll(t);
    }
}

int count_type(const FakeRadioBus& bus, PacketType type, const IRadio* from = nullptr,
               std::uint64_t since_ms = 0) {
    int n = 0;
    for (const auto& r : bus.tx_log()) {
        if (from && r.radio != from) continue;
        if (r.start_ms < since_ms) continue;
        auto p = decode_packet(r.bytes.data(), r.bytes.size());
        if (p && p->type == type) ++n;
    }
    return n;
}

std::vector<std::uint8_t> payload13(std::uint8_t seed) {
    std::vector<std::uint8_t> v(13);
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<std::uint8_t>(seed + i);
    return v;
}

// Connects host and client; returns the time at which both are Connected.
std::uint64_t connect(FakeRadioBus& bus, Node& host, Node& client, std::uint64_t t0 = 0) {
    host.link.start_host("HOST", t0);
    client.link.start_scan(t0);
    std::uint64_t t = t0;
    bool joined = false;
    for (; t < t0 + 10000; t += kStep) {
        bus.advance_to(t);
        host.link.poll(t);
        client.link.poll(t);
        if (!joined && !client.link.peers().empty()) {
            joined = client.link.join(client.link.peers()[0].session_id, t);
        }
        if (host.link.state() == LinkState::Connected && client.link.state() == LinkState::Connected) break;
    }
    return t;
}

} // namespace

TEST(LoraLink, HostBeaconsPeriodically) {
    FakeRadioBus bus;
    Node host(bus, 1);
    host.link.start_host("HOST", 0);
    EXPECT_EQ(host.link.state(), LinkState::Beaconing);
    run(bus, {&host.link}, 0, 10000);
    const int n = count_type(bus, PacketType::Beacon);
    EXPECT_GE(n, 4);
    EXPECT_LE(n, 6);
}

TEST(LoraLink, ScanListsMultipleHosts) {
    FakeRadioBus bus;
    Node h1(bus, 11, -50);
    Node h2(bus, 22, -70);
    Node scanner(bus, 33, -60);
    h1.link.start_host("ALPHA", 0);
    h2.link.start_host("BRAVO", 0);
    scanner.link.start_scan(0);
    run(bus, {&h1.link, &h2.link, &scanner.link}, 0, 3000);
    ASSERT_EQ(scanner.link.peers().size(), 2u);
    std::map<std::string, LoRaPeer> by_name;
    for (const auto& p : scanner.link.peers()) by_name[p.host_name] = p;
    ASSERT_TRUE(by_name.count("ALPHA"));
    ASSERT_TRUE(by_name.count("BRAVO"));
    EXPECT_EQ(by_name["ALPHA"].session_id, h1.link.session_id());
    EXPECT_EQ(by_name["BRAVO"].session_id, h2.link.session_id());
    EXPECT_NE(h1.link.session_id(), h2.link.session_id());
    EXPECT_EQ(by_name["ALPHA"].rssi_dbm, -60);
}

TEST(LoraLink, PeerExpires) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node scanner(bus, 2);
    host.link.start_host("HOST", 0);
    scanner.link.start_scan(0);
    run(bus, {&host.link, &scanner.link}, 0, 3000);
    ASSERT_EQ(scanner.link.peers().size(), 1u);
    host.link.close(3000);
    EXPECT_EQ(host.link.state(), LinkState::Closed);
    run(bus, {&host.link, &scanner.link}, 3005, 3000 + 8500);
    EXPECT_TRUE(scanner.link.peers().empty());
}

TEST(LoraLink, JoinConnectsBothSides) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    const std::uint64_t t = connect(bus, host, client);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.session_id(), host.link.session_id());
    const int before = count_type(bus, PacketType::Beacon);
    run(bus, {&host.link, &client.link}, t + kStep, t + 6000);
    EXPECT_EQ(count_type(bus, PacketType::Beacon), before);
}

TEST(LoraLink, LostAcceptIsRecovered) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    bool dropped = false;
    bus.set_drop_filter([&](const std::vector<std::uint8_t>& b) {
        auto p = decode_packet(b.data(), b.size());
        if (p && p->type == PacketType::Accept && !dropped) {
            dropped = true;
            return true;
        }
        return false;
    });
    const std::uint64_t t = connect(bus, host, client);
    EXPECT_TRUE(dropped);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);
    EXPECT_LE(t, 3000u + 2000u); // beacon heard by ~0, join retry within ~1-2 s
}

TEST(LoraLink, DuplicateJoinDoesNotReset) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    const std::uint16_t sid = host.link.session_id();

    // Copy the real JOIN from the log and inject it again, plus one with a
    // different nonce.
    Packet join;
    for (const auto& r : bus.tx_log()) {
        auto p = decode_packet(r.bytes.data(), r.bytes.size());
        if (p && p->type == PacketType::Join) join = *p;
    }
    bus.inject_foreign(encode_packet(join));
    Packet other = join;
    other.nonce = static_cast<std::uint16_t>(join.nonce + 1);
    bus.inject_foreign(encode_packet(other));
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    t += 1000;
    EXPECT_EQ(host.link.session_id(), sid);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);

    auto d = payload13(7);
    ASSERT_TRUE(host.link.send_data(d.data(), d.size()));
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    std::vector<std::uint8_t> got;
    client.link.take_received(got);
    EXPECT_EQ(got, d);
}

TEST(LoraLink, DataFlowsBothWays) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    std::vector<std::uint8_t> all_h, all_c, exp_h, exp_c;
    for (int i = 0; i < 20; ++i) {
        auto a = payload13(static_cast<std::uint8_t>(i));
        auto b = payload13(static_cast<std::uint8_t>(100 + i));
        // The fake bus has no cross-radio carrier sense, so simultaneous
        // sends would collide (half duplex); stagger the two directions.
        ASSERT_TRUE(host.link.send_data(a.data(), a.size()));
        exp_c.insert(exp_c.end(), a.begin(), a.end());
        exp_h.insert(exp_h.end(), b.begin(), b.end());
        for (std::uint64_t u = 0; u < 600; u += kStep) {
            t += kStep;
            bus.advance_to(t);
            host.link.poll(t);
            client.link.poll(t);
            if (u == 300) ASSERT_TRUE(client.link.send_data(b.data(), b.size()));
        }
        host.link.take_received(all_h);
        client.link.take_received(all_c);
    }
    EXPECT_EQ(all_c, exp_c);
    EXPECT_EQ(all_h, exp_h);
}

TEST(LoraLink, SessionFilterIgnoresOtherMatches) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    Packet d;
    d.type = PacketType::Data;
    d.session_id = static_cast<std::uint16_t>(host.link.session_id() + 1);
    d.data = {1, 2, 3};
    Packet b;
    b.type = PacketType::Bye;
    b.session_id = d.session_id;
    bus.inject_foreign(encode_packet(d));
    bus.inject_foreign(encode_packet(b));
    run(bus, {&host.link, &client.link}, t + kStep, t + 500);
    std::vector<std::uint8_t> got;
    EXPECT_EQ(host.link.take_received(got), 0u);
    EXPECT_EQ(client.link.take_received(got), 0u);
    EXPECT_TRUE(got.empty());
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);
}

TEST(LoraLink, ForeignPacketsAreIgnored) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::mt19937 rng(99);
    host.link.start_host("HOST", 0);
    client.link.start_scan(0);
    bool joined = false;
    std::vector<std::uint8_t> got;
    int injected = 0;
    int sent = 0;
    std::size_t expected = 0;
    // Junk keeps flowing (one packet per 25 ms) for the whole run, through
    // scanning, joining and data exchange.
    for (std::uint64_t t = 0; t < 25000 || injected < 500; t += kStep) {
        if (injected < 500 && t % 25 == 0) {
            std::vector<std::uint8_t> junk(1 + rng() % 40);
            for (auto& x : junk) x = static_cast<std::uint8_t>(rng());
            bus.inject_foreign(junk);
            ++injected;
        }
        bus.advance_to(t);
        host.link.poll(t);
        client.link.poll(t);
        if (!joined && !client.link.peers().empty()) {
            joined = client.link.join(client.link.peers()[0].session_id, t);
        }
        if (client.link.state() == LinkState::Connected && host.link.state() == LinkState::Connected &&
            t % 500 == 0 && sent < 20) {
            const auto d = payload13(static_cast<std::uint8_t>(sent));
            ASSERT_TRUE(host.link.send_data(d.data(), d.size()));
            expected += d.size();
            ++sent;
        }
        client.link.take_received(got);
    }
    EXPECT_EQ(injected, 500);
    EXPECT_EQ(sent, 20);
    EXPECT_EQ(got.size(), expected);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);
}

TEST(LoraLink, CarrierBusyBacksOff) {
    FakeRadioBus bus;
    Node host(bus, 1);
    host.link.start_host("HOST", 0);
    bus.set_channel_busy(true);
    run(bus, {&host.link}, 0, 3000);
    EXPECT_EQ(bus.tx_log().size(), 0u);
    bus.set_channel_busy(false);
    run(bus, {&host.link}, 3005, 3500);
    EXPECT_GE(bus.tx_log().size(), 1u);
}

TEST(LoraLink, PolicyDeferralRespected) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    // Burst of data from both sides.
    for (int i = 0; i < 12; ++i) {
        auto a = payload13(static_cast<std::uint8_t>(i));
        host.link.send_data(a.data(), a.size());
        client.link.send_data(a.data(), a.size());
    }
    run(bus, {&host.link, &client.link}, t + kStep, t + 8000);
    for (const IRadio* r : {static_cast<const IRadio*>(&host.radio), static_cast<const IRadio*>(&client.radio)}) {
        std::uint64_t prev = 0;
        std::size_t prev_bytes = 0;
        bool first = true;
        int n = 0;
        for (const auto& rec : bus.tx_log()) {
            if (rec.radio != r) continue;
            if (!first) {
                EXPECT_GE(rec.start_ms, prev + TxPolicy{}.airtime_ms(prev_bytes) + 50u + kEmissionPauseSafetyMarginMs);
            }
            prev = rec.start_ms;
            prev_bytes = rec.bytes.size();
            first = false;
            ++n;
        }
        EXPECT_GE(n, 2);
    }
}

TEST(LoraLink, ByeClosesPeer) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    client.link.close(t);
    EXPECT_EQ(client.link.state(), LinkState::Closed);
    run(bus, {&host.link, &client.link}, t + kStep, t + 2000);
    EXPECT_EQ(host.link.state(), LinkState::Closed);
    EXPECT_EQ(count_type(bus, PacketType::Bye, &client.radio), 1);
}

TEST(LoraLink, JoinGivesUpWhenNoHost) {
    FakeRadioBus bus;
    Node client(bus, 2);
    client.link.start_scan(0);
    ASSERT_TRUE(client.link.join(0x1234, 0));
    EXPECT_EQ(client.link.state(), LinkState::Joining);
    run(bus, {&client.link}, 0, 4500);
    EXPECT_EQ(client.link.state(), LinkState::Joining);
    run(bus, {&client.link}, 4505, 6000);
    EXPECT_EQ(client.link.state(), LinkState::Failed);
    EXPECT_EQ(count_type(bus, PacketType::Join), 5);
}

TEST(LoraLink, CloseSendsByeDuringCall) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    // Let the link go quiet so policy/gap do not defer the BYE.
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    t += 1000;
    ASSERT_EQ(count_type(bus, PacketType::Bye), 0);
    client.link.close(t);
    EXPECT_EQ(client.link.state(), LinkState::Closed);
    EXPECT_EQ(count_type(bus, PacketType::Bye, &client.radio), 1); // already sent inside close()
    run(bus, {&host.link, &client.link}, t + kStep, t + 2000);
    EXPECT_EQ(count_type(bus, PacketType::Bye, &client.radio), 1);
    EXPECT_EQ(host.link.state(), LinkState::Closed);
}

TEST(LoraLink, PendingByeIsDroppedAfterWindow) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    t += 1000;
    const std::size_t before = bus.tx_log().size();
    bus.set_channel_busy(true);
    client.link.close(t);
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000); // past the 500 ms window
    EXPECT_EQ(bus.tx_log().size(), before);
    EXPECT_EQ(client.link.state(), LinkState::Closed);
    bus.set_channel_busy(false);
    run(bus, {&host.link, &client.link}, t + 1005, t + 3000);
    EXPECT_EQ(bus.tx_log().size(), before); // no late BYE, nothing else either
    EXPECT_EQ(client.link.state(), LinkState::Closed);
}

// ---- Half-duplex deafness (SX1262 STDBY_XOSC fallback) -----------------------
//
// After its own emission a node hears nothing until its next poll() services
// TxDone and re-arms RX. Found on hardware: with a 100 ms poll the ACCEPT
// answering a JOIN always landed in the joiner's deaf window.

namespace {

struct DeafNode {
    FakeRadio& radio;
    LoRaLink link;
    std::uint64_t poll_ms;
    DeafNode(FakeRadioBus& bus, std::uint32_t seed, LinkTiming timing, std::uint64_t poll)
        : radio(bus.add_radio()), link(radio, TxPolicy{}, seed, timing), poll_ms(poll) {}
};

FakeBusConfig deaf_cfg(bool deaf = true) {
    FakeBusConfig c;
    c.carrier_sense = true;
    c.deaf_until_poll = deaf;
    return c;
}

// 1 ms simulation clock; each node is polled on its own period grid.
// The client is polled when t % period == client_phase, before the host in the
// same iteration; a nonzero phase makes the host's reply start while the
// client is still deaf (same-phase polling hides this because the host's reply
// starts in the very tick the client re-arms).
// `join_after_ms` delays the join after the first beacon was seen, so the
// host's reply is not held back by its own post-beacon ARIB pause (which can
// by coincidence push the ACCEPT past the client's deaf window).
// Returns true when both links are Connected within 20 s.
bool deaf_connect(FakeRadioBus& bus, DeafNode& host, DeafNode& client, std::uint64_t client_phase = 0,
                  std::uint64_t join_after_ms = 0) {
    host.link.start_host("HOST", 0);
    client.link.start_scan(0);
    bool joined = false;
    bool seen = false;
    std::uint64_t seen_ms = 0;
    for (std::uint64_t t = 0; t < 20000; ++t) {
        bus.advance_to(t);
        if (t % client.poll_ms == client_phase) {
            client.link.poll(t);
            if (!seen && !client.link.peers().empty()) {
                seen = true;
                seen_ms = t;
            }
            if (!joined && seen && t >= seen_ms + join_after_ms) {
                joined = client.link.join(client.link.peers()[0].session_id, t);
            }
        }
        if (t % host.poll_ms == 0) host.link.poll(t);
        if (host.link.state() == LinkState::Connected && client.link.state() == LinkState::Connected) return true;
    }
    return false;
}

} // namespace

TEST(LoraLinkDeaf, TurnaroundGuardLetsJoinHandshakeSucceed) {
    LinkTiming timing; // rx_turnaround_ms = 40
    ASSERT_EQ(timing.rx_turnaround_ms, 40u);
    FakeRadioBus bus(deaf_cfg());
    DeafNode host(bus, 1, timing, 10);
    DeafNode client(bus, 2, timing, 10);
    EXPECT_TRUE(deaf_connect(bus, host, client));
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_EQ(client.link.state(), LinkState::Connected);
}

TEST(LoraLinkDeaf, WithoutGuardAndSlowPollJoinFails) {
    // Reproduces the hardware bug: 100 ms poll, no turnaround guard.
    LinkTiming timing;
    timing.rx_turnaround_ms = 0;
    FakeRadioBus bus(deaf_cfg());
    DeafNode host(bus, 1, timing, 10);
    DeafNode client(bus, 2, timing, 100);
    EXPECT_FALSE(deaf_connect(bus, host, client));
    EXPECT_EQ(client.link.state(), LinkState::Failed);
}

TEST(LoraLinkDeaf, OffsetPollPhaseNeedsTurnaroundGuard) {
    // The join is delayed 500 ms past the first beacon so the host answers the
    // JOIN at once instead of after its post-beacon ARIB pause.
    constexpr std::uint64_t kJoinAfterMs = 500;
    for (std::uint64_t phase : {1, 2, 3}) {
        SCOPED_TRACE("client phase " + std::to_string(phase));
        {
            LinkTiming timing; // guard 40
            FakeRadioBus bus(deaf_cfg());
            DeafNode host(bus, 1, timing, 10);
            DeafNode client(bus, 2, timing, 10);
            EXPECT_TRUE(deaf_connect(bus, host, client, phase, kJoinAfterMs));
        }
        {
            LinkTiming timing; // guard 40, immediate join
            FakeRadioBus bus(deaf_cfg());
            DeafNode host(bus, 1, timing, 10);
            DeafNode client(bus, 2, timing, 10);
            EXPECT_TRUE(deaf_connect(bus, host, client, phase));
        }
        {
            LinkTiming timing;
            timing.rx_turnaround_ms = 0;
            FakeRadioBus bus(deaf_cfg());
            DeafNode host(bus, 1, timing, 10);
            DeafNode client(bus, 2, timing, 10);
            EXPECT_FALSE(deaf_connect(bus, host, client, phase, kJoinAfterMs));
        }
    }
}

TEST(LoraLinkDeaf, NoDeafnessControlConnectsWithSlowPollAndNoGuard) {
    // Same setup as WithoutGuardAndSlowPollJoinFails, but the radio is never
    // deaf: proves the failure there comes from the deafness model.
    LinkTiming timing;
    timing.rx_turnaround_ms = 0;
    FakeRadioBus bus(deaf_cfg(false));
    DeafNode host(bus, 1, timing, 10);
    DeafNode client(bus, 2, timing, 100);
    EXPECT_TRUE(deaf_connect(bus, host, client));
}

TEST(LoraLinkDeaf, DataFlowsBothWaysUnderDeafness) {
    LinkTiming timing;
    FakeRadioBus bus(deaf_cfg());
    DeafNode host(bus, 1, timing, 10);
    DeafNode client(bus, 2, timing, 10);
    ASSERT_TRUE(deaf_connect(bus, host, client));
    const auto a = payload13(1), b = payload13(50);
    ASSERT_TRUE(host.link.send_data(a.data(), a.size()));
    ASSERT_TRUE(client.link.send_data(b.data(), b.size()));
    std::vector<std::uint8_t> got_h, got_c;
    for (std::uint64_t t = 20000; t < 23000; ++t) {
        bus.advance_to(t);
        if (t % 10 == 0) {
            host.link.poll(t);
            client.link.poll(t);
        }
        host.link.take_received(got_h);
        client.link.take_received(got_c);
    }
    EXPECT_EQ(got_h, b);
    EXPECT_EQ(got_c, a);
}

// ---- Radio faults --------------------------------------------------------------
//
// Sx1262Radio latches a fault on any SPI/GPIO error: ready() goes false and
// poll() returns RadioEvent::Failed on every call from then on. poll() runs on
// the UI thread, so the link must return promptly and fail instead of looping.

TEST(LoraLink, LatchedRadioFaultFailsLinkWithoutHanging) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    ASSERT_EQ(host.link.state(), LinkState::Connected);
    const auto a = payload13(3);
    ASSERT_TRUE(host.link.send_data(a.data(), a.size()));

    host.radio.latch_fault_after_polls(0);
    const std::size_t before = host.radio.poll_calls();
    const std::size_t tx_before = bus.tx_log().size();
    t += kStep;
    bus.advance_to(t);
    host.link.poll(t);
    EXPECT_LE(host.radio.poll_calls() - before, 1u) << "poll() kept looping on RadioEvent::Failed";
    EXPECT_FALSE(host.radio.ready());
    EXPECT_EQ(host.link.state(), LinkState::Failed);
    EXPECT_FALSE(host.link.send_data(a.data(), a.size()));

    // Later polls return at once without touching the dead radio.
    const std::size_t after_fail = host.radio.poll_calls();
    run(bus, {&host.link}, t + kStep, t + 1000);
    EXPECT_EQ(host.radio.poll_calls(), after_fail);
    EXPECT_EQ(host.link.state(), LinkState::Failed);
    EXPECT_EQ(bus.tx_log().size(), tx_before); // the queued DATA was never sent
}

TEST(LoraLink, LatchedFaultWhileTransmittingFailsLink) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    t += 1000;
    const auto a = payload13(4);
    ASSERT_TRUE(host.link.send_data(a.data(), a.size()));
    const std::size_t tx_before = bus.tx_log().size();
    host.link.poll(t); // DATA goes on air
    ASSERT_EQ(bus.tx_log().size(), tx_before + 1);

    host.radio.latch_fault_after_polls(0); // e.g. BUSY stuck while servicing TxDone
    const std::size_t before = host.radio.poll_calls();
    host.link.poll(t + 1);
    EXPECT_LE(host.radio.poll_calls() - before, 1u);
    EXPECT_EQ(host.link.state(), LinkState::Failed);
}

TEST(LoraLink, LatchedFaultAfterCloseStaysClosed) {
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    host.link.close(t);
    ASSERT_EQ(host.link.state(), LinkState::Closed);
    host.radio.latch_fault_after_polls(0);
    const std::size_t before = host.radio.poll_calls();
    host.link.poll(t + kStep);
    EXPECT_LE(host.radio.poll_calls() - before, 1u);
    EXPECT_EQ(host.link.state(), LinkState::Closed); // Closed never turns into Failed
}

TEST(LoraLink, OneOffTxFailureKeepsLinkUsable) {
    // A single Failed (SX1262 TX timeout) with the radio still ready loses
    // that packet but must not fail the link.
    FakeRadioBus bus;
    Node host(bus, 1);
    Node client(bus, 2);
    std::uint64_t t = connect(bus, host, client);
    run(bus, {&host.link, &client.link}, t + kStep, t + 1000);
    t += 1000;
    const auto a = payload13(5), b = payload13(60);
    ASSERT_TRUE(host.link.send_data(a.data(), a.size()));
    host.link.poll(t); // DATA a goes on air ...
    host.radio.fail_next_poll(); // ... and times out
    host.link.poll(t + 1);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
    EXPECT_TRUE(host.radio.ready());

    ASSERT_TRUE(host.link.send_data(b.data(), b.size()));
    std::vector<std::uint8_t> got;
    for (std::uint64_t u = t + kStep; u <= t + 2000; u += kStep) {
        bus.advance_to(u);
        host.link.poll(u);
        client.link.poll(u);
        client.link.take_received(got);
    }
    EXPECT_EQ(got, b);
    EXPECT_EQ(host.link.state(), LinkState::Connected);
}

// ---- ARIB pause reference point ------------------------------------------------
//
// try_start_transmit() runs carrier sense (>= 5 ms, up to ~9 ms measured) before
// the emission starts. The 50 ms pause must count from the END of the emission,
// so the policy has to be stamped with a clock read after the start, not with
// the poll() timestamp.

namespace {

// Wraps a FakeRadio; calls `before_start` (which may advance the shared clock
// and the bus) before every transmit attempt, like a slow carrier sense.
class SlowStartRadio : public IRadio {
public:
    SlowStartRadio(FakeRadio& inner, std::function<void()> before_start)
        : inner_(inner), before_start_(std::move(before_start)) {}
    bool ready() const override { return inner_.ready(); }
    RadioStart try_start_transmit(const std::uint8_t* data, std::size_t size) override {
        before_start_();
        return inner_.try_start_transmit(data, size);
    }
    RadioPoll poll(std::uint8_t* dst, std::size_t cap) override { return inner_.poll(dst, cap); }
    void shutdown() override { inner_.shutdown(); }

private:
    FakeRadio& inner_;
    std::function<void()> before_start_;
};

} // namespace

TEST(LoraLink, EmissionPauseCountsFromActualTransmitStart) {
    FakeRadioBus bus;
    std::uint64_t clock = 0;
    FakeRadio& raw = bus.add_radio();
    int attempts = 0;
    // Odd attempts take 9 ms of carrier sense, even ones none: a slow first
    // start followed by a fast second one is the case that shortens the gap
    // when the pause is measured from the poll() timestamp.
    SlowStartRadio slow(raw, [&] {
        if (++attempts % 2 == 1) {
            clock += 9;
            bus.advance_to(clock);
        }
    });
    LoRaLink host(slow, TxPolicy{}, 1, LinkTiming{}, [&] { return clock; });
    FakeRadio& client_radio = bus.add_radio();
    LoRaLink client(client_radio, TxPolicy{}, 2);

    auto step = [&] {
        clock += kStep;
        bus.advance_to(clock);
        host.poll(clock);
        client.poll(clock);
    };
    host.start_host("HOST", clock);
    client.start_scan(clock);
    bool joined = false;
    while (clock < 10000 && !(host.state() == LinkState::Connected && client.state() == LinkState::Connected)) {
        step();
        if (!joined && !client.peers().empty()) joined = client.join(client.peers()[0].session_id, clock);
    }
    ASSERT_EQ(host.state(), LinkState::Connected);

    const std::uint64_t burst = clock;
    for (int i = 0; i < 8; ++i) {
        const auto a = payload13(static_cast<std::uint8_t>(i));
        ASSERT_TRUE(host.send_data(a.data(), a.size()));
    }
    while (clock < burst + 4000) step();

    const TxPolicy policy;
    const std::uint64_t pause = region_config(LoRaRegion::Japan).rules.pause_after_emission_ms + kEmissionPauseSafetyMarginMs;
    std::uint64_t prev = 0;
    std::size_t prev_bytes = 0;
    bool first = true;
    int n = 0;
    for (const auto& rec : bus.tx_log()) {
        if (rec.radio != &raw || rec.start_ms < burst) continue;
        if (!first) {
            // start_ms is the real start (the bus clock after carrier sense).
            EXPECT_GE(rec.start_ms, prev + policy.airtime_ms(prev_bytes) + pause)
                << "gap after the emission that started at " << prev;
        }
        prev = rec.start_ms;
        prev_bytes = rec.bytes.size();
        first = false;
        ++n;
    }
    EXPECT_EQ(n, 8);
}

// ---------------------------------------------------------------------------
// Region timing and the duty-cycle budget.
// ---------------------------------------------------------------------------

TEST(LoraLink, JapanTimingUnchanged) {
    const LinkTiming jp = link_timing_for(LoRaRegion::Japan);
    const LinkTiming def{};
    EXPECT_EQ(jp.beacon_interval_ms, def.beacon_interval_ms);
    EXPECT_EQ(jp.peer_expiry_ms, def.peer_expiry_ms);
    EXPECT_EQ(jp.join_retry_ms, def.join_retry_ms);
    EXPECT_EQ(jp.join_max_attempts, def.join_max_attempts);
    EXPECT_EQ(jp.lbt_backoff_min_ms, def.lbt_backoff_min_ms);
    EXPECT_EQ(jp.lbt_backoff_max_ms, def.lbt_backoff_max_ms);
    EXPECT_EQ(jp.tx_queue_limit, def.tx_queue_limit);
    EXPECT_EQ(jp.bye_window_ms, def.bye_window_ms);
    EXPECT_EQ(jp.rx_turnaround_ms, def.rx_turnaround_ms);
    EXPECT_EQ(link_timing_for(LoRaRegion::UnitedStates).beacon_interval_ms, 2000u);
    EXPECT_EQ(link_timing_for(LoRaRegion::UnitedStates).peer_expiry_ms, 8000u);
    EXPECT_EQ(link_timing_for(LoRaRegion::Europe).peer_expiry_ms, 20000u);
}

TEST(LoraLink, EuBeaconsEveryFiveSeconds) {
    FakeBusConfig cfg;
    cfg.region = LoRaRegion::Europe;
    FakeRadioBus bus(cfg);
    FakeRadio& radio = bus.add_radio();
    LoRaLink host(radio, TxPolicy{region_config(LoRaRegion::Europe)}, 1, link_timing_for(LoRaRegion::Europe));
    host.start_host("HOST", 0);
    run(bus, {&host}, 0, 30000);
    std::vector<std::uint64_t> starts;
    for (const auto& r : bus.tx_log()) {
        auto p = decode_packet(r.bytes.data(), r.bytes.size());
        if (p && p->type == PacketType::Beacon) starts.push_back(r.start_ms);
    }
    // 0, 5000, ..., 30000; the count tolerance (+/- one beacon) mirrors
    // HostBeaconsPeriodically, each gap is allowed one poll step of jitter.
    EXPECT_GE(starts.size(), 6u);
    EXPECT_LE(starts.size(), 8u);
    for (std::size_t i = 1; i < starts.size(); ++i) {
        EXPECT_GE(starts[i] - starts[i - 1], 5000u - kStep) << "gap before beacon " << i;
        EXPECT_LE(starts[i] - starts[i - 1], 5000u + kStep) << "gap before beacon " << i;
    }
}

TEST(LoraLink, DutyLimitHoldsTxWithoutFailing) {
    FakeBusConfig cfg;
    cfg.region = LoRaRegion::Europe;
    FakeRadioBus bus(cfg);
    const RegionConfig& eu = region_config(LoRaRegion::Europe);
    auto host_ledger = std::make_shared<AirtimeLedger>();
    FakeRadio& host_radio = bus.add_radio();
    FakeRadio& client_radio = bus.add_radio();
    LoRaLink host(host_radio, TxPolicy{eu, host_ledger}, 1, link_timing_for(LoRaRegion::Europe));
    LoRaLink client(client_radio, TxPolicy{eu}, 2, link_timing_for(LoRaRegion::Europe));

    host.start_host("HOST", 0);
    client.start_scan(0);
    std::uint64_t t = 0;
    bool joined = false;
    for (; t < 20000; t += kStep) {
        bus.advance_to(t);
        host.poll(t);
        client.poll(t);
        if (!joined && !client.peers().empty()) joined = client.join(client.peers()[0].session_id, t);
        if (host.state() == LinkState::Connected && client.state() == LinkState::Connected) break;
    }
    ASSERT_EQ(host.state(), LinkState::Connected);
    ASSERT_EQ(client.state(), LinkState::Connected);
    // Let the ACCEPT go out so the host's queue is empty.
    run(bus, {&host, &client}, t + kStep, t + 1000);
    t += 1000;
    EXPECT_EQ(host.duty_wait_ms(t), 0u);

    // Spend the whole hourly budget (10 % of 3'600'000 ms) right now.
    const std::uint64_t budget = eu.rules.duty_window_ms * eu.rules.duty_permille / 1000u;
    ASSERT_EQ(budget, 360'000u);
    host_ledger->add(t, budget);
    const std::size_t sent_before = bus.tx_log().size();

    const auto a = payload13(1);
    ASSERT_TRUE(host.send_data(a.data(), a.size()));
    run(bus, {&host, &client}, t + kStep, t + 30000);
    const std::uint64_t end = t + 30000;
    std::size_t host_tx = 0;
    for (std::size_t i = sent_before; i < bus.tx_log().size(); ++i) {
        if (bus.tx_log()[i].radio == &host_radio) ++host_tx;
    }
    EXPECT_EQ(host_tx, 0u);
    EXPECT_GT(host.duty_wait_ms(end), 0u);
    // The budget entry stamped at t frees up one window later.
    EXPECT_EQ(host.duty_wait_ms(end), t + eu.rules.duty_window_ms - end);
    EXPECT_EQ(host.state(), LinkState::Connected);
    EXPECT_EQ(client.state(), LinkState::Connected);
}
