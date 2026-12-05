/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "net_join_screen.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "bindings.h"
#include "theme.h"

#include "i18n/fonts.h"
#include "i18n/strings.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

namespace screen {
namespace {

// Peer list heights: 4 rows of 22 px + 3 px gaps, or 3 rows when the
// Wi-Fi warning (BLE) or the LoRa region line takes space.
constexpr int32_t kListHeightFull = 100;
constexpr int32_t kListHeightShort = 76;

struct JoinUi {
    viewmodel::BaseViewModel* view_model = nullptr;
    lv_obj_t* list = nullptr;             ///< container for peer buttons
    lv_obj_t* empty_label = nullptr;      ///< "Searching..." placeholder
    lv_observer_t* hosts_observer = nullptr;
};

void host_button_cb(lv_event_t* event) {
    auto* ui = static_cast<JoinUi*>(lv_event_get_user_data(event));
    auto* button = static_cast<lv_obj_t*>(lv_event_get_target(event));
    if (!ui || !ui->view_model || !button) {
        return;
    }
    // The peer's index (net_peer_*) rides in the button user_data. The
    // list is rebuilt on every host-list change, so an index captured at
    // build time always matches the current vector.
    const auto index = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(button));
    ui->view_model->join_host_at(static_cast<size_t>(index));
}

void rebuild_host_list(JoinUi* ui) {
    if (!ui || !ui->view_model || !ui->list) {
        return;
    }
    auto& view_model = *ui->view_model;
    // Transport-agnostic peer list: BLE scan results or LoRa beacon peers.
    // join_host_at() accepts the same index space.
    const size_t peer_count = view_model.net_peer_count();

    // Keep keyboard focus on the same row across rebuilds: the LoRa list is
    // rebuilt whenever a peer's RSSI changes, which must not yank focus.
    int focused_row = -1;
    if (lv_obj_t* focused = lv_group_get_focused(BaseScreen::shared_group());
        focused && lv_obj_get_parent(focused) == ui->list) {
        focused_row = static_cast<int>(lv_obj_get_index(focused));
    }

    lv_obj_clean(ui->list);

    if (ui->empty_label) {
        if (peer_count == 0) {
            lv_obj_clear_flag(ui->empty_label, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(ui->empty_label, LV_OBJ_FLAG_HIDDEN);
        }
    }

    for (size_t i = 0; i < peer_count; ++i) {
        auto* button = lv_button_create(ui->list);
        lv_obj_set_size(button, 280, 22);
        reactive::bind_theme(button, view_model.dark_mode_subject(), reactive::ThemeRole::Button);

        auto* label = lv_label_create(button);
        lv_label_set_text(label, view_model.net_peer_label(i).c_str());
        lv_obj_set_style_text_font(label, i18n::font_for_size(12), 0);
        lv_obj_center(label);

        lv_obj_set_user_data(button, reinterpret_cast<void*>(static_cast<uintptr_t>(i)));
        lv_obj_add_event_cb(button, host_button_cb, LV_EVENT_CLICKED, ui);
        lv_group_add_obj(BaseScreen::shared_group(), button);
        BaseScreen::enable_arrow_focus_navigation(button);
    }

    if (focused_row >= 0 && peer_count > 0) {
        const auto row = std::min(static_cast<size_t>(focused_row), peer_count - 1);
        lv_group_focus_obj(lv_obj_get_child(ui->list, static_cast<int32_t>(row)));
    }
}

void hosts_dirty_cb(lv_observer_t* observer, lv_subject_t*) {
    rebuild_host_list(static_cast<JoinUi*>(lv_observer_get_user_data(observer)));
}

void list_delete_cb(lv_event_t* event) {
    auto* ui = static_cast<JoinUi*>(lv_event_get_user_data(event));
    if (ui && ui->hosts_observer) {
        // Same dangling-observer hazard as the board screens: the subject
        // outlives this screen, so the observer must be detached before the
        // JoinUi it captures is freed.
        lv_observer_remove(ui->hosts_observer);
    }
    delete ui;
}

void back_cb(lv_event_t* event) {
    auto* view_model = static_cast<viewmodel::BaseViewModel*>(lv_event_get_user_data(event));
    if (view_model) {
        view_model->cancel_network();
    }
}

} // namespace

NetJoinScreen::NetJoinScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void NetJoinScreen::build_content(lv_obj_t* content) {
    auto* ui = new JoinUi();
    ui->view_model = &view_model();

    auto* title = lv_label_create(content);
    lv_label_set_text(title, i18n::tr(i18n::StrId::NetJoinTitle));
    lv_obj_set_style_text_font(title, i18n::font_for_size(18), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 6);
    reactive::bind_theme(title, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    // LoRa region + frequency ("Japan 921.8 MHz"), one 12 px line under the
    // title; the peer list then starts below it with 3 rows instead of 4.
    // Not shown when the screenshot tooling dresses the LoRa sim up as BLE.
    const std::string region = view_model().net_lora_region_label();
    const bool show_region = !region.empty() && !viewmodel::BaseViewModel::net_wifi_warn_forced();
    if (show_region) {
        auto* region_label = lv_label_create(content);
        lv_label_set_text(region_label, region.c_str());
        lv_obj_set_style_text_font(region_label, i18n::font_for_size(12), 0);
        lv_obj_align(region_label, LV_ALIGN_TOP_MID, 0, 28);
        reactive::bind_theme(region_label, view_model().dark_mode_subject(),
                             reactive::ThemeRole::Text);
    }

    // Peer list (middle strip). Up to ~4 hosts fit; realistically only one
    // or two Battleship hosts are in range at a time.
    auto* list = lv_obj_create(content);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, LV_PCT(100), show_region ? kListHeightShort : kListHeightFull);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, show_region ? 46 : 28);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(list, 3, 0);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    ui->list = list;

    auto* empty = lv_label_create(content);
    lv_label_set_text(empty, i18n::tr(view_model().net_using_lora() &&
                                              !viewmodel::BaseViewModel::net_wifi_warn_forced()
                                          ? i18n::StrId::NetJoinScanningLora
                                          : i18n::StrId::NetJoinScanningBle));
    lv_obj_set_style_text_font(empty, i18n::font_for_size(12), 0);
    lv_obj_align(empty, LV_ALIGN_TOP_MID, 0, 64);
    reactive::bind_theme(empty, view_model().dark_mode_subject(), reactive::ThemeRole::Text);
    ui->empty_label = empty;


    // Wi-Fi-on warning (BLE flows only; shared antenna). Hidden unless the
    // ViewModel's wifi-warn subject is 1; wrapped so JA/ZH/EN fit two lines.
    auto* wifi_warn = lv_label_create(content);
    lv_label_set_long_mode(wifi_warn, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(wifi_warn, 300);
    lv_obj_set_style_text_align(wifi_warn, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(wifi_warn, i18n::font_for_size(12), 0);
    lv_obj_set_style_text_color(wifi_warn, lv_color_hex(0xd2691e), 0);
    lv_label_set_text(wifi_warn, i18n::tr(i18n::StrId::NetWifiOnWarning));
    lv_obj_align(wifi_warn, LV_ALIGN_BOTTOM_MID, 0, -40);
    reactive::bind_flag(wifi_warn, view_model().net_wifi_warn_subject(), LV_OBJ_FLAG_HIDDEN, 0);

    // Bottom row: Back (scan results are the only join path).
    auto* buttons = lv_obj_create(content);
    lv_obj_remove_style_all(buttons);
    lv_obj_set_size(buttons, LV_PCT(100), 28);
    lv_obj_align(buttons, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(buttons, 12, 0);
    lv_obj_clear_flag(buttons, LV_OBJ_FLAG_SCROLLABLE);

    auto* back_button = lv_button_create(buttons);
    lv_obj_set_size(back_button, 120, 24);
    reactive::bind_theme(back_button, view_model().dark_mode_subject(), reactive::ThemeRole::Button);
    auto* back_label = lv_label_create(back_button);
    lv_label_set_text(back_label, i18n::tr(i18n::StrId::Back));
    lv_obj_set_style_text_font(back_label, i18n::font_for_size(12), 0);
    lv_obj_center(back_label);
    lv_obj_add_event_cb(back_button, back_cb, LV_EVENT_CLICKED, &view_model());
    lv_group_add_obj(BaseScreen::shared_group(), back_button);
    BaseScreen::enable_arrow_focus_navigation(back_button);

    // While the Wi-Fi warning is visible the list shrinks (3 rows) so the
    // warning line never overlaps a peer row; otherwise it keeps 100 px.
    // With the LoRa region line the list is short already and the warning
    // never shows (BLE only), so the observer is not needed there.
    if (!show_region) {
        reactive::observe_obj(
            list, view_model().net_wifi_warn_subject(),
            [](lv_observer_t* observer, lv_subject_t* subject) {
                auto* target = lv_observer_get_target_obj(observer);
                lv_obj_set_height(target, lv_subject_get_int(subject) ? kListHeightShort
                                                                      : kListHeightFull);
            });
    }

    // The delete hook rides on the list container (always present).
    lv_obj_add_event_cb(list, list_delete_cb, LV_EVENT_DELETE, ui);
    ui->hosts_observer =
        reactive::observe(view_model().net_hosts_dirty_subject(), hosts_dirty_cb, ui);

    rebuild_host_list(ui);
    lv_group_focus_obj(back_button);
}

} // namespace screen
