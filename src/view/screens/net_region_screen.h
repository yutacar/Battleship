/*
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "base_screen.h"

namespace screen {

/// LoRa region select (Japan / United States / Europe), reached the first
/// time LoRa is picked on the connection-type screen or from Settings. Each
/// row shows the region name in the current UI language and its center
/// frequency; the persisted region is checked and initially focused. Enter
/// saves via BaseViewModel::choose_lora_region(); short Esc
/// (ScreenManager::handle_short_esc) calls cancel_lora_region_page() and
/// saves nothing. UI only: this page never opens the radio or powers the Cap.
class NetRegionScreen : public BaseScreen {
public:
    NetRegionScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets);

private:
    void build_content(lv_obj_t* content) override;
};

} // namespace screen
