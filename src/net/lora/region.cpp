/**
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net/lora/region.h"

#include <algorithm>
#include <cstdio>

namespace battleship::net::lora {

namespace {

constexpr std::int8_t kAbsoluteMaxPowerDbm = 13;
constexpr std::int8_t kAbsoluteMinPowerDbm = -9;

const RegionConfig kJapan{
    LoRaRegion::Japan,
    RadioProfile{921'800'000U, 125'000U, 7U, 5U, 13, 8U, 0x12U},
    RegionRules{920'600'000U, 922'200'000U, 13, 50U, 0U, 0U},
    2000U,
    8000U,
};

const RegionConfig kUnitedStates{
    LoRaRegion::UnitedStates,
    RadioProfile{915'000'000U, 125'000U, 7U, 5U, -5, 8U, 0x12U},
    RegionRules{902'062'500U, 927'937'500U, -5, 50U, 0U, 0U},
    2000U,
    8000U,
};

const RegionConfig kEurope{
    LoRaRegion::Europe,
    RadioProfile{869'525'000U, 125'000U, 7U, 5U, 13, 8U, 0x12U},
    RegionRules{869'462'500U, 869'587'500U, 13, 50U, 100U, 3'600'000U},
    5000U,
    20000U,
};

} // namespace

const RegionConfig& region_config(LoRaRegion region) noexcept {
    switch (region) {
    case LoRaRegion::UnitedStates:
        return kUnitedStates;
    case LoRaRegion::Europe:
        return kEurope;
    case LoRaRegion::Japan:
        break;
    }
    return kJapan;
}

bool profile_allowed(const RadioProfile& p, const RegionRules& r) noexcept {
    const std::int8_t max_power = std::min(r.max_power_dbm, kAbsoluteMaxPowerDbm);
    return p.bandwidth_hz == 125'000U && p.spreading_factor >= 7U && p.spreading_factor <= 12U &&
           p.coding_rate_denominator >= 5U && p.coding_rate_denominator <= 8U &&
           p.preamble_symbols >= 8U && p.sync_word == 0x12U &&
           p.transmit_power_dbm <= max_power && p.transmit_power_dbm >= kAbsoluteMinPowerDbm &&
           p.frequency_hz >= r.min_center_hz && p.frequency_hz <= r.max_center_hz;
}

std::string format_frequency_mhz(std::uint32_t hz) {
    char frac[8];
    std::snprintf(frac, sizeof(frac), "%06u", static_cast<unsigned>(hz % 1'000'000U));
    std::string fraction(frac);
    while (fraction.size() > 1U && fraction.back() == '0') {
        fraction.pop_back();
    }
    return std::to_string(hz / 1'000'000U) + "." + fraction;
}

} // namespace battleship::net::lora
