/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 *
 * Pure SX1262 helpers (no hardware access) so the arithmetic that the Linux
 * driver depends on can be unit-tested on desktop.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace battleship::net::lora {

// GetRssiInst / GetPacketStatus report -value/2 dBm. Truncation is toward
// zero (e.g. raw 181 -> -90 dBm), i.e. toward the stronger reading.
constexpr std::int16_t sx1262_rssi_dbm(std::uint8_t raw) {
    return static_cast<std::int16_t>(-static_cast<int>(raw) / 2);
}

// Carrier sense: busy when the instantaneous RSSI is at or above threshold.
constexpr bool sx1262_carrier_busy(std::uint8_t raw_rssi, std::int16_t threshold_dbm) {
    return sx1262_rssi_dbm(raw_rssi) >= threshold_dbm;
}

// LoRa sync word register (0x0740/0x0741) bytes for an 8-bit sync word,
// e.g. 0x12 -> {0x14, 0x24}, 0x34 -> {0x34, 0x44}.
constexpr std::array<std::uint8_t, 2> sx1262_sync_word_bytes(std::uint8_t sync) {
    return {static_cast<std::uint8_t>((sync & 0xF0U) | 0x04U),
            static_cast<std::uint8_t>(((sync & 0x0FU) << 4U) | 0x04U)};
}

// RfFreq = freq * 2^25 / 32 MHz.
constexpr std::uint32_t sx1262_frequency_word(std::uint32_t frequency_hz) {
    return static_cast<std::uint32_t>((static_cast<std::uint64_t>(frequency_hz) << 25U) /
                                      32'000'000ULL);
}

// ARIB STD-T108 listen-before-talk limits for Sx1262Config::valid():
// carrier sense of at least 5 ms, threshold no higher than -80 dBm.
constexpr bool sx1262_lbt_config_valid(std::uint32_t carrier_sense_ms,
                                       std::int16_t lbt_threshold_dbm) {
    return carrier_sense_ms >= 5U && lbt_threshold_dbm <= -80;
}

// GetRssiInst reads a stale value (the previous packet's AGC level) for a
// short time after SetRx; samples are only valid this long after re-arm.
// Measured: first GetRssiInst 73-156 us after SetRx read a stale -68..-75 dBm
// (NOTES.md section 21), so 1 ms is used before RSSI sampling starts.
inline constexpr std::uint32_t kRssiSettleUs = 1000U;

// Remaining wait before carrier-sense RSSI samples are valid; 0 when settled.
constexpr std::uint32_t sx1262_cs_settle_wait_us(std::uint32_t us_since_rearm) {
    return us_since_rearm >= kRssiSettleUs ? 0U : kRssiSettleUs - us_since_rearm;
}

// SetTxParams power byte for the high-power PA: the dBm value clamped to
// [-9, 13] (13 = this project's absolute ceiling in every region) and sent as
// a two's-complement byte, e.g. -5 dBm -> 0xFB.
constexpr std::uint8_t sx1262_tx_power_byte(std::int8_t dbm) {
    const int clamped = dbm < -9 ? -9 : (dbm > 13 ? 13 : dbm);
    return static_cast<std::uint8_t>(clamped & 0xFF);
}

// CalibrateImage (0x98) argument bytes for the band containing frequency_hz,
// per the SX1262 datasheet table (section 9.2.1): 430-440 MHz 0x6B 0x6F,
// 470-510 MHz 0x75 0x81, 779-787 MHz 0xC1 0xC5, 863-870 MHz 0xD7 0xDB,
// 902-928 MHz 0xE1 0xE9. A frequency outside every band uses the band whose
// edge is nearest (ties go to the lower band). Japan (920 MHz) and US
// (915 MHz) map to 0xE1 0xE9, Europe (869.525 MHz) to 0xD7 0xDB.
constexpr std::array<std::uint8_t, 2> sx1262_image_cal_bytes(std::uint32_t frequency_hz) {
    struct Band {
        std::uint32_t low_hz;
        std::uint32_t high_hz;
        std::uint8_t first;
        std::uint8_t second;
    };
    constexpr Band kBands[]{
        {430'000'000U, 440'000'000U, 0x6BU, 0x6FU},
        {470'000'000U, 510'000'000U, 0x75U, 0x81U},
        {779'000'000U, 787'000'000U, 0xC1U, 0xC5U},
        {863'000'000U, 870'000'000U, 0xD7U, 0xDBU},
        {902'000'000U, 928'000'000U, 0xE1U, 0xE9U},
    };
    std::size_t best = 0U;
    std::uint32_t best_distance = UINT32_MAX;
    for (std::size_t i = 0U; i < sizeof(kBands) / sizeof(kBands[0]); ++i) {
        const Band& band = kBands[i];
        const std::uint32_t distance = frequency_hz < band.low_hz    ? band.low_hz - frequency_hz
                                       : frequency_hz > band.high_hz ? frequency_hz - band.high_hz
                                                                     : 0U;
        if (distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    return {kBands[best].first, kBands[best].second};
}

} // namespace battleship::net::lora
