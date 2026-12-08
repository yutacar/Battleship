/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net/lora/region.h"

#include <gtest/gtest.h>

using namespace battleship::net::lora;

namespace {

void expect_common(const RegionConfig& c) {
    EXPECT_EQ(c.profile.bandwidth_hz, 125'000U);
    EXPECT_EQ(c.profile.spreading_factor, 7U);
    EXPECT_EQ(c.profile.coding_rate_denominator, 5U);
    EXPECT_EQ(c.profile.preamble_symbols, 8U);
    EXPECT_EQ(c.profile.sync_word, 0x12U);
    EXPECT_EQ(c.rules.pause_after_emission_ms, 50U);
}

} // namespace

TEST(LoRaRegion, TableValuesMatchSpec) {
    const RegionConfig& jp = region_config(LoRaRegion::Japan);
    EXPECT_EQ(jp.region, LoRaRegion::Japan);
    expect_common(jp);
    EXPECT_EQ(jp.profile.frequency_hz, 922'200'000U);
    EXPECT_EQ(jp.profile.transmit_power_dbm, 5);
    EXPECT_EQ(jp.rules.max_power_dbm, 5);
    EXPECT_EQ(jp.rules.min_center_hz, 922'000'000U);
    EXPECT_EQ(jp.rules.max_center_hz, 923'400'000U);
    EXPECT_EQ(jp.rules.duty_permille, 100U);
    EXPECT_EQ(jp.rules.duty_window_ms, 3'600'000U);
    EXPECT_EQ(jp.beacon_interval_ms, 2000U);
    EXPECT_EQ(jp.peer_expiry_ms, 8000U);

    const RegionConfig& us = region_config(LoRaRegion::UnitedStates);
    EXPECT_EQ(us.region, LoRaRegion::UnitedStates);
    expect_common(us);
    EXPECT_EQ(us.profile.frequency_hz, 915'000'000U);
    EXPECT_EQ(us.profile.transmit_power_dbm, -5);
    EXPECT_EQ(us.rules.max_power_dbm, -5);
    EXPECT_EQ(us.rules.min_center_hz, 902'062'500U);
    EXPECT_EQ(us.rules.max_center_hz, 927'937'500U);
    EXPECT_EQ(us.rules.duty_permille, 0U);
    EXPECT_EQ(us.rules.duty_window_ms, 0U);
    EXPECT_EQ(us.beacon_interval_ms, 2000U);
    EXPECT_EQ(us.peer_expiry_ms, 8000U);

    const RegionConfig& eu = region_config(LoRaRegion::Europe);
    EXPECT_EQ(eu.region, LoRaRegion::Europe);
    expect_common(eu);
    EXPECT_EQ(eu.profile.frequency_hz, 869'525'000U);
    EXPECT_EQ(eu.profile.transmit_power_dbm, 13);
    EXPECT_EQ(eu.rules.max_power_dbm, 13);
    EXPECT_EQ(eu.rules.min_center_hz, 869'462'500U);
    EXPECT_EQ(eu.rules.max_center_hz, 869'587'500U);
    EXPECT_EQ(eu.rules.duty_permille, 100U);
    EXPECT_EQ(eu.rules.duty_window_ms, 3'600'000U);
    EXPECT_EQ(eu.beacon_interval_ms, 5000U);
    EXPECT_EQ(eu.peer_expiry_ms, 20000U);
}

TEST(LoRaRegion, AllRegionsPassOwnRules) {
    for (LoRaRegion r : {LoRaRegion::Japan, LoRaRegion::UnitedStates, LoRaRegion::Europe}) {
        const RegionConfig& c = region_config(r);
        EXPECT_TRUE(profile_allowed(c.profile, c.rules));
    }
}

TEST(LoRaRegion, RejectsOutOfBandFrequency) {
    RadioProfile p = region_config(LoRaRegion::Japan).profile;
    p.frequency_hz = 921'800'000U;
    EXPECT_FALSE(profile_allowed(p, region_config(LoRaRegion::Japan).rules));
    p = region_config(LoRaRegion::UnitedStates).profile;
    p.frequency_hz = 901'000'000U;
    EXPECT_FALSE(profile_allowed(p, region_config(LoRaRegion::UnitedStates).rules));
    p = region_config(LoRaRegion::Europe).profile;
    p.frequency_hz = 868'100'000U;
    EXPECT_FALSE(profile_allowed(p, region_config(LoRaRegion::Europe).rules));
}

TEST(LoRaRegion, RejectsExcessPower) {
    RadioProfile p = region_config(LoRaRegion::UnitedStates).profile;
    p.transmit_power_dbm = -4;
    EXPECT_FALSE(profile_allowed(p, region_config(LoRaRegion::UnitedStates).rules));
    for (LoRaRegion r : {LoRaRegion::Japan, LoRaRegion::UnitedStates, LoRaRegion::Europe}) {
        const RegionConfig& c = region_config(r);
        p = c.profile;
        p.transmit_power_dbm = 14;
        EXPECT_FALSE(profile_allowed(p, c.rules));
        p.transmit_power_dbm = -10;
        EXPECT_FALSE(profile_allowed(p, c.rules));
    }
}

TEST(LoRaRegion, RejectsNon125kBandwidthAndBadSyncWord) {
    const RegionConfig& c = region_config(LoRaRegion::Japan);
    RadioProfile p = c.profile;
    p.bandwidth_hz = 500'000U;
    EXPECT_FALSE(profile_allowed(p, c.rules));
    p = c.profile;
    p.sync_word = 0x34U;
    EXPECT_FALSE(profile_allowed(p, c.rules));
}

TEST(LoRaRegion, FormatFrequencyMhzUsesShortestExactDecimal) {
    EXPECT_EQ(format_frequency_mhz(921'800'000U), "921.8");
    EXPECT_EQ(format_frequency_mhz(915'000'000U), "915.0");
    EXPECT_EQ(format_frequency_mhz(869'525'000U), "869.525");
    EXPECT_EQ(format_frequency_mhz(902'062'500U), "902.0625");
    EXPECT_EQ(format_frequency_mhz(1U), "0.000001");
    EXPECT_EQ(format_frequency_mhz(region_config(LoRaRegion::Japan).profile.frequency_hz), "922.2");
    EXPECT_EQ(format_frequency_mhz(region_config(LoRaRegion::UnitedStates).profile.frequency_hz), "915.0");
    EXPECT_EQ(format_frequency_mhz(region_config(LoRaRegion::Europe).profile.frequency_hz), "869.525");
}
