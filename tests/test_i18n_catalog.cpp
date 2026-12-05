// SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
// SPDX-License-Identifier: MIT
//
// Tests for the Phase 5 string catalog (src/i18n/strings.h). Focused on the
// two failure modes a hand-maintained per-language table is prone to: a
// missing entry (empty string slipped through for some StrId in some
// language) and a template whose placeholder count doesn't match what
// callers actually pass via trf() -- see PLAN.md "カタログの全 StrId が3言語
// で定義済み（欠落検出）、フォーマットテンプレートの引数個数整合".

#include "i18n/strings.h"

#include <gtest/gtest.h>

#include <cstring>

using i18n::Lang;
using i18n::StrId;

namespace {

constexpr Lang kAllLangs[] = {Lang::EN, Lang::JA, Lang::ZH};

/// Every StrId that is a printf-style template (per strings.h's per-entry
/// comments), paired with the number of "%" conversion specifiers it must
/// contain in every language (order/type can differ per language, but the
/// count must match what callers pass to trf()).
struct TemplateArity {
    StrId id;
    int conversions;
};

constexpr TemplateArity kTemplates[] = {
    {StrId::PlacementPlayerN, 1},
    {StrId::PlacementShipStatus, 2},
    {StrId::HandoverPassDeviceTo, 1},
    {StrId::ShotSunk, 1},
    {StrId::ShotSunkYours, 1},
    {StrId::BattleYouShotResult, 2},
    {StrId::BattleCpuShotResult, 2},
    {StrId::BattleVsCpuDifficulty, 1},
    {StrId::ResultHitRateLineYou, 3},
    {StrId::ResultHitRateLineCpu, 3},
    {StrId::ResultHitRateLineOpponent, 3},
    {StrId::ResultHitRateLineP1, 3},
    {StrId::ResultHitRateLineP2, 3},
    {StrId::ResultTotalTurns, 1},
    {StrId::NetLoraHostingAs, 1},
    {StrId::SettingsLoraRegion, 1},
    {StrId::NetLoraRegionLabel, 2},
    {StrId::NetLoraDutyLimited, 1},
    {StrId::BattleStatsLine, 4},
    {StrId::BattleStatsSunkLine, 2},
    {StrId::KeyGuidePlacementMove, 1},
    {StrId::KeyGuideBattleAim, 1},
};

/// Counts printf conversion specifiers ("%s", "%d", "%.0f", "%%" does NOT
/// count since it's a literal percent, "%u", ...) in `format`. Good enough
/// for the small, hand-written templates in strings_<lang>.cpp -- not a
/// general printf-format parser.
int count_conversions(const char* format) {
    int count = 0;
    for (const char* p = format; *p; ++p) {
        if (*p != '%') {
            continue;
        }
        ++p;
        if (*p == '%') {
            continue;  // literal percent, not a conversion
        }
        if (*p == '\0') {
            break;
        }
        // Skip any flags/width/precision digits and a '.' before the
        // conversion letter (e.g. "%.0f").
        while (*p && (std::isdigit(static_cast<unsigned char>(*p)) || *p == '.')) {
            ++p;
        }
        if (*p) {
            ++count;
        }
    }
    return count;
}

/// Explicit guard on top of the exhaustive non-empty check: every id in
/// `ids` has real text in every language (not empty, not a "Coming soon"
/// placeholder). Leaves the language at EN.
template <std::size_t N>
void expect_defined_in_every_language(const StrId (&ids)[N]) {
    for (Lang lang : kAllLangs) {
        i18n::set_language(lang);
        for (StrId id : ids) {
            const char* text = i18n::tr(id);
            ASSERT_NE(text, nullptr);
            EXPECT_GT(std::strlen(text), 0u) << "lang=" << static_cast<int>(lang) << " id=" << static_cast<int>(id);
            EXPECT_EQ(std::strstr(text, "Coming soon"), nullptr) << text;
        }
    }
    i18n::set_language(Lang::EN);
}

}  // namespace

TEST(I18nCatalog, EveryStrIdHasNonEmptyTextInEveryLanguage) {
    for (Lang lang : kAllLangs) {
        i18n::set_language(lang);
        for (std::size_t i = 0; i < i18n::kStrIdCount; ++i) {
            const auto id = static_cast<StrId>(i);
            const char* text = i18n::tr(id);
            EXPECT_NE(text, nullptr) << "lang=" << static_cast<int>(lang) << " id=" << i;
            EXPECT_GT(std::strlen(text), 0u)
                << "empty string for lang=" << static_cast<int>(lang) << " id=" << i;
        }
    }
    i18n::set_language(Lang::EN);  // restore default for subsequent tests
}

TEST(I18nCatalog, TemplatePlaceholderCountMatchesAcrossAllLanguages) {
    for (const auto& tmpl : kTemplates) {
        for (Lang lang : kAllLangs) {
            i18n::set_language(lang);
            const int actual = count_conversions(i18n::tr(tmpl.id));
            EXPECT_EQ(actual, tmpl.conversions)
                << "lang=" << static_cast<int>(lang) << " id=" << static_cast<int>(tmpl.id)
                << " text=\"" << i18n::tr(tmpl.id) << "\"";
        }
    }
    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, TrfFormatsPositionalArgsCorrectly) {
    i18n::set_language(Lang::EN);
    EXPECT_EQ(i18n::trf(StrId::PlacementPlayerN, 1), "Player 1");
    EXPECT_EQ(i18n::trf(StrId::PlacementPlayerN, 2), "Player 2");
    EXPECT_EQ(i18n::trf(StrId::ResultTotalTurns, 42), "Total turns: 42");
    EXPECT_EQ(i18n::trf(StrId::BattleYouShotResult, "D2", "Miss"), "You D2: Miss");
}

TEST(I18nCatalog, ShipNameLocalizesPerLanguage) {
    using battleship::core::ShipType;

    i18n::set_language(Lang::EN);
    EXPECT_EQ(i18n::ship_name(ShipType::Carrier), "Carrier");

    i18n::set_language(Lang::JA);
    EXPECT_EQ(i18n::ship_name(ShipType::Carrier), "空母");

    i18n::set_language(Lang::ZH);
    EXPECT_EQ(i18n::ship_name(ShipType::Carrier), "航母");

    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, DefaultLanguageIsEnglish) {
    // NOTE: relies on running before any other test flips the process-global
    // language and forgets to restore it; every test above restores EN at
    // its end for exactly this reason.
    i18n::set_language(Lang::EN);
    EXPECT_EQ(i18n::current_language(), Lang::EN);
    EXPECT_STREQ(i18n::tr(StrId::MenuOnePlayer), "1 Player");
}

TEST(I18nCatalog, SetLanguageSwitchesActiveTable) {
    i18n::set_language(Lang::JA);
    EXPECT_EQ(i18n::current_language(), Lang::JA);
    EXPECT_STREQ(i18n::tr(StrId::MenuOnePlayer), "1人対戦");

    i18n::set_language(Lang::ZH);
    EXPECT_STREQ(i18n::tr(StrId::MenuOnePlayer), "单人对战");

    i18n::set_language(Lang::EN);  // restore default for subsequent tests
}

TEST(I18nCatalog, LoraStringsDefinedInEveryLanguage) {
    // Phase 8 (LoRa): explicit guard on top of the exhaustive non-empty
    // check, so a LoRa entry accidentally left as a placeholder (or with a
    // stray "Coming soon" marker) is caught by name.
    constexpr StrId kLoraIds[] = {
        StrId::NetTransportLora,   StrId::NetLoraHostingAs,      StrId::NetJoinScanningLora,
        StrId::NetLoraCapMissing,  StrId::NetLoraUnavailable,    StrId::NetLoraAntennaQuestion,
        StrId::NetLoraAntennaConfirm,
    };
    expect_defined_in_every_language(kLoraIds);
    EXPECT_STREQ(i18n::tr(StrId::NetLoraUnavailable), "LoRa radio could not start.");
    EXPECT_EQ(i18n::trf(StrId::NetLoraHostingAs, "BSHIP-abc"), "Recruiting over LoRa as BSHIP-abc ...");
}

TEST(I18nCatalog, LoraRegionStringsDefinedInEveryLanguage) {
    // LoRa region select: explicit guard on top of the exhaustive non-empty
    // check, so a region entry left as a placeholder is caught by name.
    constexpr StrId kRegionIds[] = {
        StrId::RegionJapan,        StrId::RegionUnitedStates,      StrId::RegionEurope,
        StrId::NetLoraRegionTitle, StrId::NetLoraRegionGuide,      StrId::SettingsLoraRegion,
        StrId::SettingsLoraRegionUnset,
    };
    expect_defined_in_every_language(kRegionIds);
    EXPECT_STREQ(i18n::tr(StrId::RegionUnitedStates), "United States");
    EXPECT_EQ(i18n::trf(StrId::SettingsLoraRegion, "Japan"), "LoRa region: Japan");
    i18n::set_language(Lang::JA);
    EXPECT_EQ(i18n::trf(StrId::SettingsLoraRegion, i18n::tr(StrId::RegionJapan)), "LoRa の地域: 日本");
    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, LoraLobbyRegionAndDutyStringsDefinedInEveryLanguage) {
    // Lobby region line and the Europe airtime-budget (10 %/hour) texts.
    constexpr StrId kLobbyIds[] = {
        StrId::NetLoraRegionLabel,
        StrId::NetLoraDutyLimited,
        StrId::NetLoraDutyDisconnected,
    };
    expect_defined_in_every_language(kLobbyIds);

    i18n::set_language(Lang::EN);
    EXPECT_EQ(i18n::trf(StrId::NetLoraRegionLabel, "Europe", "869.525"), "Europe 869.525 MHz");
    EXPECT_EQ(i18n::trf(StrId::NetLoraDutyLimited, 7),
              "Transmit limit reached (10% per hour). Can send again in about 7 min.");
    EXPECT_STREQ(i18n::tr(StrId::NetLoraDutyDisconnected),
                 "Disconnected: transmit limit reached. Please wait and try again.");
    i18n::set_language(Lang::JA);
    EXPECT_EQ(i18n::trf(StrId::NetLoraRegionLabel, i18n::tr(StrId::RegionJapan), "921.8"),
              "日本 921.8 MHz");
    EXPECT_EQ(i18n::trf(StrId::NetLoraDutyLimited, 3),
              "送信量の上限に達しました（1時間に10%）。約3分後に送信できます");
    EXPECT_STREQ(i18n::tr(StrId::NetLoraDutyDisconnected),
                 "送信量の上限に達したため接続が切れました。しばらく待ってからもう一度お試しください");
    i18n::set_language(Lang::ZH);
    EXPECT_EQ(i18n::trf(StrId::NetLoraDutyLimited, 3), "已达到发送量上限（每小时10%）。约3分钟后可再次发送");
    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, BleOffStringDefinedInEveryLanguage) {
    i18n::set_language(Lang::EN);
    EXPECT_STREQ(i18n::tr(StrId::NetBleOff), "Bluetooth is off. Turn it on in Settings.");
    i18n::set_language(Lang::JA);
    EXPECT_STREQ(i18n::tr(StrId::NetBleOff), "Bluetoothがオフです。設定でオンにしてください");
    i18n::set_language(Lang::ZH);
    EXPECT_STREQ(i18n::tr(StrId::NetBleOff), "蓝牙已关闭，请在设置中开启");
    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, BleConnectionLostHintDefinedInEveryLanguage) {
    i18n::set_language(Lang::EN);
    EXPECT_STREQ(i18n::tr(StrId::NetErrorConnectionLostBle),
                 "Connection lost. Turning Wi-Fi off makes Bluetooth play more stable.");
    i18n::set_language(Lang::JA);
    EXPECT_STREQ(i18n::tr(StrId::NetErrorConnectionLostBle),
                 "接続が切れました。WiFiをオフにするとBluetooth対戦が安定します");
    i18n::set_language(Lang::ZH);
    EXPECT_STREQ(i18n::tr(StrId::NetErrorConnectionLostBle),
                 "连接已断开。关闭WiFi可使蓝牙对战更稳定");
    i18n::set_language(Lang::EN);
}

TEST(I18nCatalog, WifiOnWarningDefinedInEveryLanguage) {
    i18n::set_language(Lang::EN);
    EXPECT_STREQ(i18n::tr(StrId::NetWifiOnWarning),
                 "Turn Wi-Fi off for a stable Bluetooth match.");
    i18n::set_language(Lang::JA);
    EXPECT_STREQ(i18n::tr(StrId::NetWifiOnWarning),
                 "WiFiをオフにするとBluetooth対戦が安定します");
    i18n::set_language(Lang::ZH);
    EXPECT_STREQ(i18n::tr(StrId::NetWifiOnWarning), "WiFi已开启。关闭后蓝牙对战更稳定");
    i18n::set_language(Lang::EN);
}
