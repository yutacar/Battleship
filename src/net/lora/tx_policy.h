/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 *
 * Region-generic LoRa transmit policy: the per-emission airtime limit, the
 * pause after each emission, and (when the region has one, e.g. Europe
 * 869.525 MHz: 10 % over one hour) a sliding-window airtime budget. The radio
 * profile and rules come from the region table (region.h). Ported from
 * LoraMessenger (src/adapters/radio/japan_920_radio_policy.{h,cpp}, MIT, same
 * author) as Japan920Policy, generalised to RegionConfig. Headless: no LVGL,
 * no hardware access.
 */

#pragma once

#include "net/lora/region.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>

namespace battleship::net::lora {

using RadioTick = std::uint64_t;

// Extra pause added on top of RegionRules::pause_after_emission_ms (so
// 50 + 5 = 55 ms effective). The policy is stamped with a millisecond clock
// read just after the radio accepted SetTx, while the real emission starts a
// little later (SPI transfer, PA ramp) and both clock reads are truncated to
// whole milliseconds. This margin absorbs that SPI/clock granularity so the
// >= 50 ms pause after the END of our own emission holds by construction,
// not only on average.
constexpr RadioTick kEmissionPauseSafetyMarginMs = 5U;

enum class TxDecisionStatus { Allowed, Deferred, Locked, Invalid };

struct TxDecision {
    TxDecisionStatus status{TxDecisionStatus::Locked};
    RadioTick not_before_ms{0U};
    // Deferred because the region's airtime budget is spent (not because of
    // the pause after the previous emission).
    bool duty_limited{false};
};

// Emissions (start stamp, airtime) inside a sliding window. An entry stops
// counting at start + window (exactly). Can be shared by several policies so
// all of them draw from one budget.
class AirtimeLedger {
public:
    void add(RadioTick start_ms, RadioTick airtime_ms);
    // Drops entries that no longer count at now_ms for this window.
    void prune(RadioTick now_ms, RadioTick window_ms);
    // Airtime of the entries still inside the window at now_ms.
    RadioTick used_ms(RadioTick now_ms, RadioTick window_ms) const;
    // First time >= now_ms at which used + airtime_ms <= budget_ms (now_ms
    // itself if it already fits); max RadioTick if it never can.
    RadioTick earliest_fit_ms(RadioTick now_ms, RadioTick window_ms, RadioTick budget_ms,
                              RadioTick airtime_ms) const;
    std::size_t size() const noexcept { return entries_.size(); }

private:
    struct Entry {
        RadioTick start_ms;
        RadioTick airtime_ms;
    };
    std::deque<Entry> entries_;
};

// Enforces the per-emission limit (calculated airtime enforced as <= 400 ms),
// the pause after the previous emission's end and, when
// RegionRules::duty_permille > 0, the airtime budget
// duty_window_ms * duty_permille / 1000 over a sliding window.
// Listen-before-talk (carrier sense >= 5 ms) is the transport's responsibility.
// record() must be stamped with a clock read AFTER the radio started the
// emission (not the time evaluate() was called before carrier sense), because
// the next start is scheduled at stamp + airtime + pause + safety margin.
// record() of a decision that is not Allowed is a protocol error and
// invalidates the policy. A profile failing profile_allowed() makes the
// policy permanently invalid.
// Cheap to copy: copies share the airtime ledger (the pause state is per
// copy). With a budget and no ledger supplied, a private ledger is created.
class TxPolicy {
public:
    explicit TxPolicy(const RegionConfig& cfg = region_config(LoRaRegion::Japan),
                      std::shared_ptr<AirtimeLedger> ledger = nullptr) noexcept;

    TxDecision evaluate(RadioTick now_ms, std::size_t bytes) noexcept;
    void record(RadioTick now_ms, std::size_t bytes) noexcept;

    RadioTick airtime_ms(std::size_t bytes) const noexcept;
    bool valid() const noexcept;

private:
    RadioProfile profile_;
    RegionRules rules_;
    RadioTick budget_ms_{0U};
    std::shared_ptr<AirtimeLedger> ledger_;
    RadioTick last_now_ms_{0U};
    RadioTick next_transmit_ms_{0U};
    bool clock_started_{false};
    bool valid_{false};
};

} // namespace battleship::net::lora
