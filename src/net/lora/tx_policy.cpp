/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 *
 * Ported from LoraMessenger japan_920_radio_policy.cpp (MIT, same author).
 */

#include "net/lora/tx_policy.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace battleship::net::lora {
namespace {

constexpr std::size_t kMaximumDatagramBytes = 255U;
// Japan's ARIB limit is < 4 s per emission; this project keeps a 10x margin
// and applies the same cap in every region.
constexpr RadioTick kMaximumAirtimeMs = 400U;
constexpr RadioTick kNever = std::numeric_limits<RadioTick>::max();

RadioTick saturating_add(RadioTick left, RadioTick right) noexcept {
    const auto maximum = std::numeric_limits<RadioTick>::max();
    return left > maximum - right ? maximum : left + right;
}

// An entry counts while now < start + window.
bool counts(RadioTick start_ms, RadioTick now_ms, RadioTick window_ms) noexcept {
    return now_ms < saturating_add(start_ms, window_ms);
}

// duty_window_ms * duty_permille / 1000; 0 (which invalidates a policy with
// duty_permille > 0) for a nonsensical rule: over 100 % or overflowing.
RadioTick duty_budget_ms(const RegionRules& rules) noexcept {
    if (rules.duty_permille == 0U || rules.duty_permille > 1000U ||
        rules.duty_window_ms > kNever / 1000U) {
        return 0U;
    }
    return rules.duty_window_ms * rules.duty_permille / 1000U;
}

} // namespace

void AirtimeLedger::add(RadioTick start_ms, RadioTick airtime_ms) {
    entries_.push_back({start_ms, airtime_ms});
}

void AirtimeLedger::prune(RadioTick now_ms, RadioTick window_ms) {
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const Entry& e) { return !counts(e.start_ms, now_ms, window_ms); }),
                   entries_.end());
}

RadioTick AirtimeLedger::used_ms(RadioTick now_ms, RadioTick window_ms) const {
    RadioTick used = 0U;
    for (const Entry& e : entries_) {
        if (counts(e.start_ms, now_ms, window_ms)) used = saturating_add(used, e.airtime_ms);
    }
    return used;
}

RadioTick AirtimeLedger::earliest_fit_ms(RadioTick now_ms, RadioTick window_ms, RadioTick budget_ms,
                                         RadioTick airtime_ms) const {
    if (airtime_ms > budget_ms) return kNever;
    RadioTick used = used_ms(now_ms, window_ms);
    if (used <= budget_ms - airtime_ms) return now_ms;
    // Entries may arrive slightly out of order when several policies share
    // the ledger: let the still-counting ones expire in start order.
    std::vector<Entry> live;
    for (const Entry& e : entries_) {
        if (counts(e.start_ms, now_ms, window_ms)) live.push_back(e);
    }
    std::sort(live.begin(), live.end(),
              [](const Entry& a, const Entry& b) { return a.start_ms < b.start_ms; });
    for (const Entry& e : live) {
        used -= std::min(used, e.airtime_ms);
        if (used <= budget_ms - airtime_ms) {
            return std::max(now_ms, saturating_add(e.start_ms, window_ms));
        }
    }
    return kNever; // unreachable: with every entry expired, used == 0
}

TxPolicy::TxPolicy(const RegionConfig& cfg, std::shared_ptr<AirtimeLedger> ledger) noexcept
    : profile_(cfg.profile),
      rules_(cfg.rules),
      budget_ms_(duty_budget_ms(cfg.rules)),
      ledger_(std::move(ledger)),
      valid_(profile_allowed(cfg.profile, cfg.rules) &&
             (cfg.rules.duty_permille == 0U || budget_ms_ > 0U)) {
    if (rules_.duty_permille > 0U && !ledger_) {
        ledger_ = std::make_shared<AirtimeLedger>();
    }
}

TxDecision TxPolicy::evaluate(RadioTick now_ms, std::size_t bytes) noexcept {
    if (!valid_ || bytes == 0U || bytes > kMaximumDatagramBytes) {
        return {TxDecisionStatus::Invalid, 0U};
    }
    if (clock_started_ && now_ms < last_now_ms_) {
        valid_ = false;
        return {TxDecisionStatus::Locked, 0U};
    }
    clock_started_ = true;
    last_now_ms_ = now_ms;

    const auto airtime = airtime_ms(bytes);
    if (airtime == 0U || airtime > kMaximumAirtimeMs) {
        return {TxDecisionStatus::Invalid, 0U};
    }
    const bool has_budget = rules_.duty_permille > 0U;
    if (has_budget && airtime > budget_ms_) {
        return {TxDecisionStatus::Invalid, 0U}; // can never fit
    }
    if (now_ms < next_transmit_ms_) {
        return {TxDecisionStatus::Deferred, next_transmit_ms_};
    }
    if (has_budget) {
        const RadioTick window = rules_.duty_window_ms;
        if (ledger_->used_ms(now_ms, window) > budget_ms_ - airtime) {
            return {TxDecisionStatus::Deferred,
                    ledger_->earliest_fit_ms(now_ms, window, budget_ms_, airtime), true};
        }
    }
    return {TxDecisionStatus::Allowed, now_ms};
}

void TxPolicy::record(RadioTick now_ms, std::size_t bytes) noexcept {
    if (!valid_) {
        return;
    }
    const auto decision = evaluate(now_ms, bytes);
    if (decision.status != TxDecisionStatus::Allowed) {
        valid_ = false;
        return;
    }
    const auto airtime = airtime_ms(bytes);
    next_transmit_ms_ = saturating_add(
        saturating_add(saturating_add(now_ms, airtime), rules_.pause_after_emission_ms),
        kEmissionPauseSafetyMarginMs);
    if (rules_.duty_permille > 0U) {
        ledger_->prune(now_ms, rules_.duty_window_ms);
        ledger_->add(now_ms, airtime);
    }
}

bool TxPolicy::valid() const noexcept {
    return valid_;
}

RadioTick TxPolicy::airtime_ms(std::size_t bytes) const noexcept {
    if (!profile_allowed(profile_, rules_) || bytes == 0U ||
        bytes > kMaximumDatagramBytes) {
        return 0U;
    }

    const double sf = static_cast<double>(profile_.spreading_factor);
    const double symbol_seconds =
        std::ldexp(1.0, profile_.spreading_factor) /
        static_cast<double>(profile_.bandwidth_hz);
    const double low_data_rate_optimization =
        symbol_seconds >= 0.016 ? 1.0 : 0.0;
    const double numerator =
        8.0 * static_cast<double>(bytes) - 4.0 * sf + 28.0 + 16.0;
    const double denominator =
        4.0 * (sf - 2.0 * low_data_rate_optimization);
    const double coded_groups =
        std::max(0.0, std::ceil(numerator / denominator));
    const double payload_symbols =
        8.0 + coded_groups *
                  static_cast<double>(profile_.coding_rate_denominator);
    const double total_symbols =
        static_cast<double>(profile_.preamble_symbols) + 4.25 +
        payload_symbols;
    const double milliseconds = total_symbols * symbol_seconds * 1'000.0;
    if (milliseconds <= 0.0 ||
        milliseconds >
            static_cast<double>(std::numeric_limits<RadioTick>::max())) {
        return 0U;
    }
    return static_cast<RadioTick>(std::ceil(milliseconds));
}

} // namespace battleship::net::lora
