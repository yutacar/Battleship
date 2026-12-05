/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 *
 * LoRa region table (Japan 920 MHz, US 915 MHz, Europe 869.525 MHz): the fixed
 * Battleship radio profile and regulatory rules for each selectable region.
 * Headless: no LVGL, no hardware access.
 */

#pragma once

#include <cstdint>
#include <string>

namespace battleship::net::lora {

enum class LoRaRegion { Japan, UnitedStates, Europe };

struct RadioProfile {
    std::uint32_t frequency_hz;
    std::uint32_t bandwidth_hz{125'000U};
    std::uint8_t spreading_factor{7U};
    std::uint8_t coding_rate_denominator{5U};
    std::int8_t transmit_power_dbm;
    std::uint16_t preamble_symbols{8U};
    std::uint8_t sync_word{0x12U};
};

struct RegionRules {
    std::uint32_t min_center_hz;
    std::uint32_t max_center_hz;
    std::int8_t max_power_dbm;
    std::uint64_t pause_after_emission_ms{50U};
    // duty_permille == 0 means no duty-cycle budget.
    std::uint32_t duty_permille{0U};
    std::uint64_t duty_window_ms{0U};
};

struct RegionConfig {
    LoRaRegion region;
    RadioProfile profile;
    RegionRules rules;
    std::uint32_t beacon_interval_ms;
    std::uint32_t peer_expiry_ms;
};

const RegionConfig& region_config(LoRaRegion region) noexcept;

// True when the profile fits the Battleship radio envelope (BW 125 kHz,
// SF 7..12, CR 4/5..4/8, preamble >= 8, sync 0x12, power in [-9, 13] dBm and
// <= the region limit) and its frequency lies inside the region's band.
bool profile_allowed(const RadioProfile& p, const RegionRules& r) noexcept;

// `hz` as MHz with the shortest exact decimal fraction, at least one digit
// (921'800'000 -> "921.8", 915'000'000 -> "915.0", 869'525'000 -> "869.525").
// No unit suffix; UI text adds " MHz".
std::string format_frequency_mhz(std::uint32_t hz);

} // namespace battleship::net::lora
