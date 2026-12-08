/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net/lora/region.h"
#include "net/lora/tx_policy.h"

#include <gtest/gtest.h>

#include <limits>
#include <memory>

using namespace battleship::net::lora;

namespace {

const RegionConfig& japan() { return region_config(LoRaRegion::Japan); }
const RegionConfig& us() { return region_config(LoRaRegion::UnitedStates); }
const RegionConfig& eu() { return region_config(LoRaRegion::Europe); }

constexpr RadioTick kEuWindowMs = 3'600'000U;
constexpr RadioTick kEuBudgetMs = 360'000U;

// Sends 255-byte emissions back to back (each at the end of the previous
// pause) starting at `t` until the policy reports a duty-limited deferral.
// Returns the time of that deferral; `count` receives the number sent.
RadioTick fill_until_duty_limited(TxPolicy& policy, RadioTick t, int& count) {
    count = 0;
    for (;;) {
        const auto d = policy.evaluate(t, 255);
        if (d.status == TxDecisionStatus::Deferred && d.duty_limited) return t;
        EXPECT_EQ(d.status, TxDecisionStatus::Allowed) << "t=" << t;
        if (d.status != TxDecisionStatus::Allowed) return t;
        policy.record(t, 255);
        ++count;
        const auto pause = policy.evaluate(t, 255);
        EXPECT_EQ(pause.status, TxDecisionStatus::Deferred);
        EXPECT_FALSE(pause.duty_limited);
        t = pause.not_before_ms;
    }
}

} // namespace

TEST(LoraPolicy, DefaultProfileIsBattleshipProfile) {
    const RadioProfile p = japan().profile;
    EXPECT_EQ(p.frequency_hz, 922'200'000U);
    EXPECT_EQ(p.bandwidth_hz, 125'000U);
    EXPECT_EQ(p.spreading_factor, 7U);
    EXPECT_EQ(p.coding_rate_denominator, 5U);
    EXPECT_EQ(p.transmit_power_dbm, 5);
    EXPECT_EQ(p.preamble_symbols, 8U);
    EXPECT_EQ(p.sync_word, 0x12U);
    EXPECT_TRUE(profile_allowed(p, japan().rules));
    EXPECT_TRUE(TxPolicy{}.valid());
}

TEST(LoraPolicy, RejectsIllegalProfiles) {
    const RegionRules& r = japan().rules;
    RadioProfile p = japan().profile;
    p.frequency_hz = 868'000'000U;
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.transmit_power_dbm = 6;  // above the certified 5.0 mW-class setting
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.transmit_power_dbm = 13;  // the pre-1.2.1 setting (20 mW)
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.bandwidth_hz = 250'000U;
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.frequency_hz = 921'800'000U;  // the pre-1.2.1 setting, outside the certification
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.frequency_hz = 921'900'000U;
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.frequency_hz = 923'500'000U;
    EXPECT_FALSE(profile_allowed(p, r));
    p = japan().profile;
    p.frequency_hz = 922'000'000U;
    EXPECT_TRUE(profile_allowed(p, r));
    p.frequency_hz = 923'400'000U;
    EXPECT_TRUE(profile_allowed(p, r));
    p = japan().profile;
    p.sync_word = 0x34U;
    EXPECT_FALSE(profile_allowed(p, r));
}

TEST(LoraPolicy, AirtimeSf7) {
    TxPolicy policy;
    EXPECT_GE(policy.airtime_ms(18), 41U);
    EXPECT_LE(policy.airtime_ms(18), 52U);
    EXPECT_GE(policy.airtime_ms(65), 110U);
    EXPECT_LE(policy.airtime_ms(65), 135U);
}

TEST(LoraPolicy, PauseIsMeasuredFromEmissionEnd) {
    // Reference point: record() is stamped with the time the emission
    // started; the next start is allowed at stamp + airtime (= emission end)
    // + 50 ms ARIB pause + kEmissionPauseSafetyMarginMs.
    TxPolicy policy;
    const RadioTick air = policy.airtime_ms(65);
    const RadioTick gap = japan().rules.pause_after_emission_ms + kEmissionPauseSafetyMarginMs;
    ASSERT_EQ(japan().rules.pause_after_emission_ms, 50U);
    ASSERT_EQ(gap, 55U);
    ASSERT_EQ(policy.evaluate(0, 65).status, TxDecisionStatus::Allowed);
    policy.record(0, 65);
    const auto early = policy.evaluate(air + gap - 1, 18);
    EXPECT_EQ(early.status, TxDecisionStatus::Deferred);
    EXPECT_EQ(early.not_before_ms, air + gap);
    EXPECT_EQ(policy.evaluate(air + gap, 18).status, TxDecisionStatus::Allowed);
}

TEST(LoraPolicy, PauseFollowsTheRecordStampNotTheEvaluateTime) {
    // evaluate() at 0, the radio's carrier sense takes 9 ms, record() is
    // stamped at 9: the pause counts from the emission that started at 9.
    TxPolicy policy;
    const RadioTick air = policy.airtime_ms(18);
    ASSERT_EQ(policy.evaluate(0, 18).status, TxDecisionStatus::Allowed);
    policy.record(9, 18);
    const auto d = policy.evaluate(9, 18);
    ASSERT_EQ(d.status, TxDecisionStatus::Deferred);
    EXPECT_EQ(d.not_before_ms, 9 + air + 50 + kEmissionPauseSafetyMarginMs);
}

TEST(LoraPolicy, BackToBackCadenceIsAirtimePlusPause) {
    // Until the 10 % hourly budget runs out, the only spacing between
    // emissions is the 50 ms pause (+ safety margin) after each one ends.
    TxPolicy policy;
    const RadioTick air = policy.airtime_ms(18);
    RadioTick t = 0;
    RadioTick total = 0;
    while (total + air <= 300'000U) {
        const auto d = policy.evaluate(t, 18);
        ASSERT_EQ(d.status, TxDecisionStatus::Allowed) << "t=" << t;
        policy.record(t, 18);
        total += air;
        const auto next = policy.evaluate(t, 18);
        ASSERT_EQ(next.status, TxDecisionStatus::Deferred);
        ASSERT_EQ(next.not_before_ms, t + air + 50 + kEmissionPauseSafetyMarginMs);
        t = next.not_before_ms;
    }
    EXPECT_GT(total, 290'000U);
}

TEST(LoraPolicy, AirtimeOfLargestPacketBelowLimit) {
    TxPolicy policy;
    EXPECT_LE(policy.airtime_ms(80), 400U);
    // Even the 255-byte maximum is exactly 400 ms: allowed (rule is > 400 Invalid).
    EXPECT_EQ(policy.airtime_ms(255), 400U);
    EXPECT_EQ(policy.evaluate(0, 255).status, TxDecisionStatus::Allowed);
    EXPECT_EQ(policy.evaluate(0, 0).status, TxDecisionStatus::Invalid);
    EXPECT_EQ(policy.evaluate(0, 256).status, TxDecisionStatus::Invalid);
}

TEST(LoraPolicy, ClockRegressionLocks) {
    TxPolicy policy;
    ASSERT_EQ(policy.evaluate(1000, 18).status, TxDecisionStatus::Allowed);
    EXPECT_EQ(policy.evaluate(999, 18).status, TxDecisionStatus::Locked);
}

TEST(TxPolicy, EuDefersWhenHourlyBudgetSpent) {
    TxPolicy policy(eu());
    ASSERT_TRUE(policy.valid());
    ASSERT_EQ(policy.airtime_ms(255), 400U);
    int count = 0;
    const RadioTick t = fill_until_duty_limited(policy, 0, count);
    // 900 x 400 ms = 360'000 ms = 10 % of the hour; the 901st does not fit.
    EXPECT_EQ(count, 900);
    const auto d = policy.evaluate(t, 255);
    ASSERT_EQ(d.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(d.duty_limited);
    // The oldest emission started at 0; its expiry frees 400 ms, enough.
    EXPECT_EQ(d.not_before_ms, 0U + kEuWindowMs);
    // A smaller datagram does not fit either (budget is exactly spent).
    const auto small = policy.evaluate(t, 18);
    EXPECT_EQ(small.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(small.duty_limited);
}

TEST(TxPolicy, JapanDefersWhenHourlyBudgetSpent) {
    // Japan carries the same 10 % / hour budget as Europe (360 s/h).
    TxPolicy policy(japan());
    ASSERT_TRUE(policy.valid());
    ASSERT_EQ(policy.airtime_ms(255), 400U);
    int count = 0;
    const RadioTick t = fill_until_duty_limited(policy, 0, count);
    EXPECT_EQ(count, 900);
    const auto d = policy.evaluate(t, 255);
    ASSERT_EQ(d.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(d.duty_limited);
    EXPECT_EQ(d.not_before_ms, 0U + kEuWindowMs);
}

TEST(TxPolicy, EuAllowsAgainAfterWindow) {
    TxPolicy policy(eu());
    int count = 0;
    const RadioTick t = fill_until_duty_limited(policy, 0, count);
    const auto d = policy.evaluate(t, 255);
    ASSERT_TRUE(d.duty_limited);
    const auto just_before = policy.evaluate(d.not_before_ms - 1, 255);
    EXPECT_EQ(just_before.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(just_before.duty_limited);
    EXPECT_EQ(policy.evaluate(d.not_before_ms, 255).status, TxDecisionStatus::Allowed);
    policy.record(d.not_before_ms, 255);
    EXPECT_TRUE(policy.valid());
}

TEST(TxPolicy, PauseDeferralIsNotDutyLimited) {
    for (const RegionConfig* cfg : {&japan(), &eu()}) {
        TxPolicy policy(*cfg);
        const RadioTick air = policy.airtime_ms(18);
        ASSERT_EQ(policy.evaluate(0, 18).status, TxDecisionStatus::Allowed);
        policy.record(0, 18);
        const auto d = policy.evaluate(air + 54, 18);
        EXPECT_EQ(d.status, TxDecisionStatus::Deferred);
        EXPECT_FALSE(d.duty_limited);
        EXPECT_EQ(d.not_before_ms, air + 55);
        const auto ok = policy.evaluate(air + 55, 18);
        EXPECT_EQ(ok.status, TxDecisionStatus::Allowed);
        EXPECT_FALSE(ok.duty_limited);
    }
}

TEST(TxPolicy, SharedLedgerCountsAcrossPolicies) {
    auto ledger = std::make_shared<AirtimeLedger>();
    TxPolicy first(eu(), ledger);
    TxPolicy second(eu(), ledger);
    TxPolicy unrelated(eu());

    // `first` spends all but 400 ms of the hourly budget.
    RadioTick t = 0;
    for (int i = 0; i < 899; ++i) {
        ASSERT_EQ(first.evaluate(t, 255).status, TxDecisionStatus::Allowed) << "i=" << i;
        first.record(t, 255);
        t = first.evaluate(t, 255).not_before_ms;
    }
    EXPECT_EQ(ledger->used_ms(t, kEuWindowMs), kEuBudgetMs - 400U);

    // `second` has its own pause state but shares the budget: one more
    // 400 ms emission fits, the next does not.
    ASSERT_EQ(second.evaluate(t, 255).status, TxDecisionStatus::Allowed);
    second.record(t, 255);
    const RadioTick after = second.evaluate(t, 255).not_before_ms;
    const auto d = second.evaluate(after, 255);
    EXPECT_EQ(d.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(d.duty_limited);
    EXPECT_EQ(d.not_before_ms, kEuWindowMs);
    const auto f = first.evaluate(after, 255);
    EXPECT_EQ(f.status, TxDecisionStatus::Deferred);
    EXPECT_TRUE(f.duty_limited);

    // A policy with its own ledger is unaffected.
    EXPECT_EQ(unrelated.evaluate(after, 255).status, TxDecisionStatus::Allowed);
}

TEST(TxPolicy, UsIgnoresBudget) {
    for (const RegionConfig* cfg : {&us()}) {
        TxPolicy policy(*cfg);
        ASSERT_TRUE(policy.valid());
        const RadioTick air = policy.airtime_ms(255);
        RadioTick t = 0;
        RadioTick total = 0;
        while (t < 3'700'000U) {
            const auto d = policy.evaluate(t, 255);
            ASSERT_EQ(d.status, TxDecisionStatus::Allowed) << "t=" << t;
            ASSERT_FALSE(d.duty_limited);
            policy.record(t, 255);
            total += air;
            const auto next = policy.evaluate(t, 255);
            ASSERT_EQ(next.status, TxDecisionStatus::Deferred);
            ASSERT_FALSE(next.duty_limited);
            t = next.not_before_ms;
        }
        EXPECT_GT(total, kEuBudgetMs);
    }
}

TEST(TxPolicy, InvalidProfileRejectsEverything) {
    RegionConfig cfg = us();
    cfg.profile.frequency_hz = 868'100'000U;
    TxPolicy policy(cfg);
    EXPECT_FALSE(policy.valid());
    EXPECT_EQ(policy.evaluate(0, 18).status, TxDecisionStatus::Invalid);
    EXPECT_EQ(policy.evaluate(10'000, 255).status, TxDecisionStatus::Invalid);
    EXPECT_EQ(policy.airtime_ms(18), 0U);
    policy.record(0, 18);
    EXPECT_FALSE(policy.valid());
}

TEST(TxPolicy, DutyWithoutWindowIsInvalid) {
    RegionConfig cfg = eu();
    cfg.rules.duty_window_ms = 0U;
    TxPolicy policy(cfg);
    EXPECT_FALSE(policy.valid());
    EXPECT_EQ(policy.evaluate(0, 18).status, TxDecisionStatus::Invalid);
}

TEST(TxPolicy, RecordOfDutyLimitedDecisionInvalidates) {
    TxPolicy policy(eu());
    int count = 0;
    const RadioTick t = fill_until_duty_limited(policy, 0, count);
    policy.record(t, 255);
    EXPECT_FALSE(policy.valid());
    EXPECT_EQ(policy.evaluate(kEuWindowMs * 2, 18).status, TxDecisionStatus::Invalid);
}

TEST(AirtimeLedger, EarliestFitAndPruning) {
    constexpr RadioTick kWindow = 1000U;
    constexpr RadioTick kBudget = 100U;
    constexpr RadioTick kNever = std::numeric_limits<RadioTick>::max();
    AirtimeLedger ledger;
    ledger.add(0, 40);
    ledger.add(300, 30);
    ledger.add(600, 20);

    EXPECT_EQ(ledger.used_ms(700, kWindow), 90U);
    // An entry expires exactly at start + window.
    EXPECT_EQ(ledger.used_ms(999, kWindow), 90U);
    EXPECT_EQ(ledger.used_ms(1000, kWindow), 50U);
    EXPECT_EQ(ledger.used_ms(1300, kWindow), 20U);
    EXPECT_EQ(ledger.used_ms(1600, kWindow), 0U);

    EXPECT_EQ(ledger.earliest_fit_ms(700, kWindow, kBudget, 10), 700U);
    EXPECT_EQ(ledger.earliest_fit_ms(700, kWindow, kBudget, 50), 1000U);
    EXPECT_EQ(ledger.earliest_fit_ms(700, kWindow, kBudget, 75), 1300U);
    EXPECT_EQ(ledger.earliest_fit_ms(700, kWindow, kBudget, 100), 1600U);
    EXPECT_EQ(ledger.earliest_fit_ms(1100, kWindow, kBudget, 50), 1100U);
    EXPECT_EQ(ledger.earliest_fit_ms(700, kWindow, kBudget, 101), kNever);

    EXPECT_EQ(ledger.size(), 3U);
    ledger.prune(1300, kWindow);
    EXPECT_EQ(ledger.size(), 1U);
    EXPECT_EQ(ledger.used_ms(1300, kWindow), 20U);
    EXPECT_EQ(ledger.earliest_fit_ms(1300, kWindow, kBudget, 90), 1600U);
}
