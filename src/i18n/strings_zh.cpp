/**
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 *
 * Simplified Chinese string table. Kept terse for the same layout-budget
 * reasons as strings_ja.cpp (PLAN.md: "直訳より簡潔さ優先", 320x170).
 */
#include "i18n/strings_table.h"

namespace i18n::detail {

// clang-format off
const Table kChineseTable = [] {
    Table t{};
    t[static_cast<std::size_t>(StrId::AppTitle)] = "Battleship";
    t[static_cast<std::size_t>(StrId::ComingSoon)] = "（即将推出）";
    t[static_cast<std::size_t>(StrId::MenuQuitHint)] = "Esc x2: 退出";
    t[static_cast<std::size_t>(StrId::MenuQuitArmed)] = "再按一次 Esc 退出";
    t[static_cast<std::size_t>(StrId::Back)] = "返回";
    t[static_cast<std::size_t>(StrId::Cancel)] = "取消";
    t[static_cast<std::size_t>(StrId::Connect)] = "连接";

    t[static_cast<std::size_t>(StrId::MenuTwoPlayerHotseat)] = "双人对战（轮流）";
    t[static_cast<std::size_t>(StrId::MenuOnePlayer)] = "单人对战";
    t[static_cast<std::size_t>(StrId::MenuNetworkPlay)] = "联网对战";
    t[static_cast<std::size_t>(StrId::MenuSettings)] = "设置";

    t[static_cast<std::size_t>(StrId::SettingsTitle)] = "设置";
    t[static_cast<std::size_t>(StrId::SettingsLanguageLabel)] = "语言";
    t[static_cast<std::size_t>(StrId::SettingsLanguageEnglish)] = "English";
    t[static_cast<std::size_t>(StrId::SettingsLanguageJapanese)] = "日本語";
    t[static_cast<std::size_t>(StrId::SettingsLanguageChinese)] = "简体中文";
    t[static_cast<std::size_t>(StrId::SettingsLoraRegion)] = "LoRa 地区: %s";
    t[static_cast<std::size_t>(StrId::SettingsLoraRegionUnset)] = "未设置";

    t[static_cast<std::size_t>(StrId::DifficultyTitle)] = "选择难度";
    t[static_cast<std::size_t>(StrId::DifficultyEasyLabel)] = "简单";
    t[static_cast<std::size_t>(StrId::DifficultyEasyDesc)] = "随机射击，命中后追击";
    t[static_cast<std::size_t>(StrId::DifficultyNormalLabel)] = "普通";
    t[static_cast<std::size_t>(StrId::DifficultyNormalDesc)] = "精准瞄准，偶尔失误";
    t[static_cast<std::size_t>(StrId::DifficultyHardLabel)] = "困难";
    t[static_cast<std::size_t>(StrId::DifficultyHardDesc)] = "概率计算全力搜索";

    t[static_cast<std::size_t>(StrId::ShipCarrier)] = "航母";
    t[static_cast<std::size_t>(StrId::ShipBattleship)] = "战舰";
    t[static_cast<std::size_t>(StrId::ShipCruiser)] = "巡洋舰";
    t[static_cast<std::size_t>(StrId::ShipSubmarine)] = "潜艇";
    t[static_cast<std::size_t>(StrId::ShipDestroyer)] = "驱逐舰";

    t[static_cast<std::size_t>(StrId::PlacementPlayerN)] = "玩家%d";
    t[static_cast<std::size_t>(StrId::PlacementPlaceYourFleetSuffix)] = "：布置舰队";
    t[static_cast<std::size_t>(StrId::PlacementPlaceYourFleetSolo)] = "请布置你的舰队";
    t[static_cast<std::size_t>(StrId::OrientationHorizontal)] = "横向";
    t[static_cast<std::size_t>(StrId::OrientationVertical)] = "纵向";
    t[static_cast<std::size_t>(StrId::PlacementShipStatus)] = "%s（%s）";
    t[static_cast<std::size_t>(StrId::PlacementFleetReady)] = "布置完成";
    t[static_cast<std::size_t>(StrId::PlacementConfirmNext)] = "确认 → 下一步";

    t[static_cast<std::size_t>(StrId::HandoverPassDeviceTo)] = "请将设备交给%s";
    t[static_cast<std::size_t>(StrId::HandoverDontPeek)] = "请勿偷看对方的舰队！";
    t[static_cast<std::size_t>(StrId::HandoverReady)] = "准备好了（Enter）";

    t[static_cast<std::size_t>(StrId::BattleTitleNet)] = "联网对战";
    t[static_cast<std::size_t>(StrId::BattleTitleVsCpu)] = "对战 CPU";
    t[static_cast<std::size_t>(StrId::BattleTitleP1Fire)] = "P1 开火！";
    t[static_cast<std::size_t>(StrId::BattleTitleP2Fire)] = "P2 开火！";
    t[static_cast<std::size_t>(StrId::BattleTargetsLabel)] = "攻击盘";
    t[static_cast<std::size_t>(StrId::BattleYourFleetLabel)] = "我方舰队";
    t[static_cast<std::size_t>(StrId::ShotMiss)] = "未命中";
    t[static_cast<std::size_t>(StrId::ShotHit)] = "命中！";
    t[static_cast<std::size_t>(StrId::ShotSunk)] = "击沉：%s！";
    t[static_cast<std::size_t>(StrId::ShotAlreadyTargeted)] = "已攻击过";
    t[static_cast<std::size_t>(StrId::ShotSunkYours)] = "你的%s被击沉！";
    t[static_cast<std::size_t>(StrId::BattleYouShotResult)] = "你 %s: %s";
    t[static_cast<std::size_t>(StrId::BattleCpuShotResult)] = "CPU %s: %s";
    t[static_cast<std::size_t>(StrId::BattleVsCpuDifficulty)] = "对战 CPU（%s）";

    t[static_cast<std::size_t>(StrId::ResultYouWin)] = "你赢了！";
    t[static_cast<std::size_t>(StrId::ResultCpuWins)] = "CPU 获胜";
    t[static_cast<std::size_t>(StrId::ResultOpponentWins)] = "对方获胜";
    t[static_cast<std::size_t>(StrId::ResultPlayer1Wins)] = "玩家1获胜";
    t[static_cast<std::size_t>(StrId::ResultPlayer2Wins)] = "玩家2获胜";
    t[static_cast<std::size_t>(StrId::ResultHitRateLineYou)] = "你: %d/%d发 (%.0f%%)";
    t[static_cast<std::size_t>(StrId::ResultHitRateLineCpu)] = "CPU: %d/%d发 (%.0f%%)";
    t[static_cast<std::size_t>(StrId::ResultHitRateLineOpponent)] = "对方: %d/%d发 (%.0f%%)";
    t[static_cast<std::size_t>(StrId::ResultHitRateLineP1)] = "P1: %d/%d发 (%.0f%%)";
    t[static_cast<std::size_t>(StrId::ResultHitRateLineP2)] = "P2: %d/%d发 (%.0f%%)";
    t[static_cast<std::size_t>(StrId::ResultTotalTurns)] = "总回合数: %d";
    t[static_cast<std::size_t>(StrId::ResultRematch)] = "再来一局";
    t[static_cast<std::size_t>(StrId::ResultTitle)] = "返回标题";

    t[static_cast<std::size_t>(StrId::NetworkPlayTitle)] = "联网对战";
    t[static_cast<std::size_t>(StrId::NetworkHostGame)] = "创建主机";
    t[static_cast<std::size_t>(StrId::NetworkJoinGame)] = "加入对战";

    t[static_cast<std::size_t>(StrId::NetLobbyHostingTitle)] = "主机中";
    t[static_cast<std::size_t>(StrId::NetLobbyJoiningTitle)] = "连接中";
    t[static_cast<std::size_t>(StrId::NetLobbyWaitingForOpponent)] = "等待对手加入...";
    t[static_cast<std::size_t>(StrId::NetLobbyWaitingForHost)] = "等待主机响应...";
    t[static_cast<std::size_t>(StrId::NetCouldNotStartConnection)] = "无法建立连接";

    t[static_cast<std::size_t>(StrId::NetJoinTitle)] = "加入对战";


    t[static_cast<std::size_t>(StrId::NetErrorTitle)] = "网络错误";
    t[static_cast<std::size_t>(StrId::NetErrorOkBackToTitle)] = "确定 - 返回标题";
    t[static_cast<std::size_t>(StrId::NetErrorConnectionLost)] = "连接已断开";
    t[static_cast<std::size_t>(StrId::NetWifiOnWarning)] = "WiFi已开启。关闭后蓝牙对战更稳定";
    t[static_cast<std::size_t>(StrId::NetErrorConnectionLostBle)] = "连接已断开。关闭WiFi可使蓝牙对战更稳定";

    t[static_cast<std::size_t>(StrId::NetTransportTitle)] = "连接方式";
    t[static_cast<std::size_t>(StrId::NetTransportBle)] = "蓝牙 (BLE)";
    t[static_cast<std::size_t>(StrId::NetTransportLora)] = "LoRa";
    t[static_cast<std::size_t>(StrId::NetTransportDeviceOnly)] = "（仅实机）";
    t[static_cast<std::size_t>(StrId::NetTransportMethodLine)] = "连接方式：%s";
    t[static_cast<std::size_t>(StrId::NetLobbyAdvertisingAs)] = "正在以 %s 广播...";
    t[static_cast<std::size_t>(StrId::NetLobbyConnectingToBle)] = "正在连接 %s ...";
    t[static_cast<std::size_t>(StrId::NetJoinScanningBle)] = "正在扫描附近的主机...";
    t[static_cast<std::size_t>(StrId::NetBleUnavailable)] = "蓝牙不可用";
    t[static_cast<std::size_t>(StrId::NetBleOff)] = "蓝牙已关闭，请在设置中开启";
    t[static_cast<std::size_t>(StrId::NetLoraHostingAs)] = "正在通过 LoRa 招募: %s ...";
    t[static_cast<std::size_t>(StrId::NetJoinScanningLora)] = "正在搜索 LoRa 主机...";
    t[static_cast<std::size_t>(StrId::NetLoraCapMissing)] = "未找到 Cap LoRa-1262。请关机安装后重试。";
    t[static_cast<std::size_t>(StrId::NetLoraUnavailable)] = "无法启动 LoRa 无线。";
    t[static_cast<std::size_t>(StrId::NetLoraAntennaQuestion)] = "天线已安装吗？未安装天线发射可能损坏 Cap。";
    t[static_cast<std::size_t>(StrId::NetLoraAntennaConfirm)] = "Enter: 是   Esc: 返回";
    t[static_cast<std::size_t>(StrId::NetLoraRegionTitle)] = "LoRa 地区";
    t[static_cast<std::size_t>(StrId::NetLoraRegionGuide)] = "请选择使用 LoRa 的地区。频率和功率将按照该地区的无线电规定调整。不支持中国及其他地区。";
    t[static_cast<std::size_t>(StrId::RegionJapan)] = "日本";
    t[static_cast<std::size_t>(StrId::RegionUnitedStates)] = "美国";
    t[static_cast<std::size_t>(StrId::RegionEurope)] = "欧洲";
    t[static_cast<std::size_t>(StrId::NetLoraRegionLabel)] = "%s %s MHz";
    // "%%" is a literal percent sign (the text goes through trf()).
    t[static_cast<std::size_t>(StrId::NetLoraDutyLimited)] = "已达到发送量上限（每小时10%%）。约%d分钟后可再次发送";
    t[static_cast<std::size_t>(StrId::NetLoraDutyDisconnected)] = "已达到发送量上限，连接已断开。请稍后再试";

    t[static_cast<std::size_t>(StrId::NetYou)] = "你";
    t[static_cast<std::size_t>(StrId::NetFoe)] = "对方";
    t[static_cast<std::size_t>(StrId::NetWaitingOpponentPlacing)] = "等待对方布置舰队...";
    t[static_cast<std::size_t>(StrId::NetYourTurnFire)] = "轮到你了，开火！";
    t[static_cast<std::size_t>(StrId::NetShotFiredWaiting)] = "已开火，等待结果...";
    t[static_cast<std::size_t>(StrId::NetWaitingOpponentAttack)] = "等待对方攻击...";
    t[static_cast<std::size_t>(StrId::NetVictory)] = "胜利！";
    t[static_cast<std::size_t>(StrId::NetDefeat)] = "失败...";
    t[static_cast<std::size_t>(StrId::NetEnemySunkPrefix)] = "  已击沉: ";
    t[static_cast<std::size_t>(StrId::ConfirmAbandonTitle)] = "要中断对战吗？";
    t[static_cast<std::size_t>(StrId::ConfirmAbandonNetHint)] = "将断开与对手的连接。";
    t[static_cast<std::size_t>(StrId::ConfirmYes)] = "是";
    t[static_cast<std::size_t>(StrId::ConfirmNo)] = "否";

    t[static_cast<std::size_t>(StrId::BattleStatsLine)] = "%s %d/%d (%.0f%%)";
    t[static_cast<std::size_t>(StrId::BattleStatsSunkLine)] = "击沉%d / 损失%d";

    t[static_cast<std::size_t>(StrId::KeyGuidePlacementMove)] = "%s:移动  Enter:放置";
    t[static_cast<std::size_t>(StrId::KeyGuidePlacementModify)] = "R:旋转  X:随机布置";
    t[static_cast<std::size_t>(StrId::KeyGuidePlacementUndo)] = "BS:撤销  Esc:返回";
    t[static_cast<std::size_t>(StrId::KeyGuideBattleAim)] = "%s:瞄准  Enter:开火";
    t[static_cast<std::size_t>(StrId::KeyGuideBattleEsc)] = "Esc:中断";
    t[static_cast<std::size_t>(StrId::KeyGuideHandover)] = "Enter:开始  Esc:中断";
    return t;
}();
// clang-format on

}  // namespace i18n::detail
