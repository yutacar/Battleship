/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net/lora/sx1262_math.h"

#include <gtest/gtest.h>

using namespace battleship::net::lora;

TEST(Sx1262Math, RssiConversion) {
    EXPECT_EQ(sx1262_rssi_dbm(0), 0);
    EXPECT_EQ(sx1262_rssi_dbm(180), -90);
    EXPECT_EQ(sx1262_rssi_dbm(181), -90);
    EXPECT_EQ(sx1262_rssi_dbm(182), -91);
    EXPECT_EQ(sx1262_rssi_dbm(255), -127);
}

TEST(Sx1262Math, CarrierBusyAtOrAboveThreshold) {
    EXPECT_TRUE(sx1262_carrier_busy(179, -90));  // -89
    EXPECT_TRUE(sx1262_carrier_busy(180, -90));  // -90, equal => busy
    EXPECT_FALSE(sx1262_carrier_busy(182, -90)); // -91
    EXPECT_FALSE(sx1262_carrier_busy(255, -90));
}

TEST(Sx1262Math, SyncWordBytes) {
    EXPECT_EQ(sx1262_sync_word_bytes(0x12), (std::array<std::uint8_t, 2>{0x14, 0x24}));
    EXPECT_EQ(sx1262_sync_word_bytes(0x34), (std::array<std::uint8_t, 2>{0x34, 0x44}));
}

TEST(Sx1262Math, FrequencyWord) {
    // 921.8 MHz * 2^25 / 32 MHz
    EXPECT_EQ(sx1262_frequency_word(921'800'000U), 966577356U);
    EXPECT_EQ(sx1262_frequency_word(915'000'000U), 959'447'040U);
}

TEST(Sx1262Math, LbtConfigLimits) {
    EXPECT_TRUE(sx1262_lbt_config_valid(5, -90));
    EXPECT_TRUE(sx1262_lbt_config_valid(5, -80));
    EXPECT_FALSE(sx1262_lbt_config_valid(4, -90));
    EXPECT_FALSE(sx1262_lbt_config_valid(5, -79));
    EXPECT_FALSE(sx1262_lbt_config_valid(0, -90));
}

TEST(Sx1262Math, CarrierSenseSettleWait) {
    EXPECT_EQ(sx1262_cs_settle_wait_us(0), 1000U);
    EXPECT_EQ(sx1262_cs_settle_wait_us(80), 920U);
    EXPECT_EQ(sx1262_cs_settle_wait_us(1000), 0U);
    EXPECT_EQ(sx1262_cs_settle_wait_us(5000), 0U);
}

TEST(Sx1262Math, TxPowerByte) {
    EXPECT_EQ(sx1262_tx_power_byte(-5), 0xFBU);
    EXPECT_EQ(sx1262_tx_power_byte(13), 13U);
    EXPECT_EQ(sx1262_tx_power_byte(20), 13U);   // clamped to the 13 dBm ceiling
    EXPECT_EQ(sx1262_tx_power_byte(-12), 0xF7U); // clamped to -9 dBm
    EXPECT_EQ(sx1262_tx_power_byte(0), 0U);
    EXPECT_EQ(sx1262_tx_power_byte(-9), 0xF7U);
}

TEST(Sx1262Math, ImageCalBytes) {
    using Bytes = std::array<std::uint8_t, 2>;
    // Regions this app uses.
    EXPECT_EQ(sx1262_image_cal_bytes(921'800'000U), (Bytes{0xE1U, 0xE9U}));  // Japan
    EXPECT_EQ(sx1262_image_cal_bytes(915'000'000U), (Bytes{0xE1U, 0xE9U}));  // US
    EXPECT_EQ(sx1262_image_cal_bytes(869'525'000U), (Bytes{0xD7U, 0xDBU}));  // Europe
    // The other datasheet bands.
    EXPECT_EQ(sx1262_image_cal_bytes(433'000'000U), (Bytes{0x6BU, 0x6FU}));
    EXPECT_EQ(sx1262_image_cal_bytes(490'000'000U), (Bytes{0x75U, 0x81U}));
    EXPECT_EQ(sx1262_image_cal_bytes(783'000'000U), (Bytes{0xC1U, 0xC5U}));
    // Outside every band: the nearest band is used.
    EXPECT_EQ(sx1262_image_cal_bytes(150'000'000U), (Bytes{0x6BU, 0x6FU}));
    EXPECT_EQ(sx1262_image_cal_bytes(600'000'000U), (Bytes{0x75U, 0x81U}));
    EXPECT_EQ(sx1262_image_cal_bytes(700'000'000U), (Bytes{0xC1U, 0xC5U}));
    EXPECT_EQ(sx1262_image_cal_bytes(880'000'000U), (Bytes{0xD7U, 0xDBU}));
    EXPECT_EQ(sx1262_image_cal_bytes(890'000'000U), (Bytes{0xE1U, 0xE9U}));
    EXPECT_EQ(sx1262_image_cal_bytes(960'000'000U), (Bytes{0xE1U, 0xE9U}));
}
