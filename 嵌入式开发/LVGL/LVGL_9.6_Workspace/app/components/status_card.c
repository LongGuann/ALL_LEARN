#include "components/status_card.h"

status_card_t status_card_create(lv_obj_t *parent, const char *title,
                                 const char *value, const char *detail)
{
    status_card_t card;
    card.root = lv_obj_create(parent);
    lv_obj_set_size(card.root, LV_PCT(30), 146);
    lv_obj_set_flex_grow(card.root, 1);
    lv_obj_set_style_min_width(card.root, 220, 0);
    lv_obj_set_style_bg_color(card.root, lv_color_white(), 0);
    lv_obj_set_style_border_color(card.root, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_border_width(card.root, 1, 0);
    lv_obj_set_style_radius(card.root, 16, 0);
    lv_obj_set_style_pad_all(card.root, 20, 0);
    lv_obj_set_flex_flow(card.root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(card.root, 8, 0);
    lv_obj_set_scrollable(card.root, false);

    lv_obj_t *label = lv_label_create(card.root);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_color(label, lv_color_hex(0x64748B), 0);
    card.value = lv_label_create(card.root);
    lv_label_set_text(card.value, value);
    lv_obj_set_style_text_font(card.value, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(card.value, lv_color_hex(0x0F172A), 0);
    label = lv_label_create(card.root);
    lv_label_set_text(label, detail);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(0x64748B), 0);
    return card;
}
