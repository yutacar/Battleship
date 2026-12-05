/*
 * SPDX-FileCopyrightText: 2026 yutacar
 *
 * SPDX-License-Identifier: MIT
 */

#include "net_region_screen.h"

#include "asset_manager.h"
#include "base_viewmodel.h"
#include "bindings.h"
#include "theme.h"

#include "i18n/fonts.h"
#include "i18n/settings.h"
#include "i18n/strings.h"

#include <array>
#include <optional>
#include <string>

namespace screen {
namespace {

using i18n::LoRaRegionPref;
using i18n::StrId;

constexpr std::array<LoRaRegionPref, 3> kRegions = {{
    LoRaRegionPref::Japan,
    LoRaRegionPref::UnitedStates,
    LoRaRegionPref::Europe,
}};

void select_cb(lv_event_t* event) {
    auto* region = static_cast<const LoRaRegionPref*>(lv_event_get_user_data(event));
    auto* button = static_cast<lv_obj_t*>(lv_event_get_target(event));
    auto* view_model = static_cast<viewmodel::BaseViewModel*>(lv_obj_get_user_data(button));
    if (region && view_model) {
        // choose_lora_region() loads another screen, destroying this one
        // (and `button`) -- touch nothing afterwards.
        view_model->choose_lora_region(*region);
    }
}

} // namespace

NetRegionScreen::NetRegionScreen(viewmodel::BaseViewModel& view_model, app::AssetManager& assets)
    : BaseScreen(view_model, assets) {
    init();
}

void NetRegionScreen::build_content(lv_obj_t* content) {
    auto* title = lv_label_create(content);
    lv_label_set_text(title, i18n::tr(StrId::NetLoraRegionTitle));
    lv_obj_set_style_text_font(title, i18n::font_for_size(18), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 6);
    reactive::bind_theme(title, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    // Up to three wrapped lines in every language.
    auto* guide = lv_label_create(content);
    lv_label_set_long_mode(guide, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_width(guide, 300);
    lv_label_set_text(guide, i18n::tr(StrId::NetLoraRegionGuide));
    lv_obj_set_style_text_font(guide, i18n::font_for_size(12), 0);
    lv_obj_set_style_text_align(guide, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(guide, LV_ALIGN_TOP_MID, 0, 32);
    reactive::bind_theme(guide, view_model().dark_mode_subject(), reactive::ThemeRole::Text);

    auto* menu = lv_obj_create(content);
    lv_obj_remove_style_all(menu);
    lv_obj_set_size(menu, LV_PCT(100), 68);
    lv_obj_align(menu, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_flex_flow(menu, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(menu, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(menu, 3, 0);
    lv_obj_clear_flag(menu, LV_OBJ_FLAG_SCROLLABLE);

    const std::optional<LoRaRegionPref> current = view_model().lora_region_pref();
    lv_obj_t* focus_target = nullptr;

    for (const auto& region : kRegions) {
        auto* button = lv_button_create(menu);
        lv_obj_set_size(button, 240, 20);
        reactive::bind_theme(button, view_model().dark_mode_subject(), reactive::ThemeRole::Button);

        // Region names follow the current UI language (unlike the language
        // list on Settings), so font_for_size is right here.
        auto* label = lv_label_create(button);
        const std::string text = std::string(viewmodel::BaseViewModel::lora_region_name(region)) +
                                 "  " + viewmodel::BaseViewModel::lora_region_frequency_text(region);
        lv_label_set_text(label, text.c_str());
        lv_obj_set_style_text_font(label, i18n::font_for_size(12), 0);
        lv_obj_center(label);

        if (current && *current == region) {
            lv_obj_add_state(button, LV_STATE_CHECKED);
            focus_target = button;
        }
        lv_obj_set_user_data(button, &view_model());
        lv_obj_add_event_cb(button, select_cb, LV_EVENT_CLICKED,
                            const_cast<LoRaRegionPref*>(&region));
        lv_group_add_obj(BaseScreen::shared_group(), button);
        BaseScreen::enable_arrow_focus_navigation(button);
        if (!focus_target) {
            focus_target = button;  // unset: first row
        }
    }

    if (focus_target) {
        lv_group_focus_obj(focus_target);
    }
}

} // namespace screen
