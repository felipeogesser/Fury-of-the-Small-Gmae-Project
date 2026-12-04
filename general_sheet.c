#include "general_sheet.h"
#include "localization.h"
#include "general_internal.h"
#include "spreadsheet.h"
#include "ui.h"

const char *general_sheet_type_name(enum BattalionType type) {

    switch (type) {
        case TEMPLAR: return localized(TEXT_TEMPLAR);
        case CAVALRY: return localized(TEXT_CAVALRY);
        case GUARDSMEN: return localized(TEXT_GUARDSMEN);
        case SWORDSMEN: return localized(TEXT_SWORDSMEN);
        case ARCHERS: return localized(TEXT_ARCHERS);
        default: return localized(TEXT_BATTALION);
    }

}

const char *general_sheet_rarity_name(enum Rarity rarity) {

    switch (rarity) {
        case UNIQUE: return localized(TEXT_UNIQUE);
        case RARE: return localized(TEXT_RARE);
        case COMMON: return localized(TEXT_COMMON);
        default: return "";
    }

}

void general_sheet_fill(StatSheet *sheet, const General *general) {

    const BattalionSpreadsheet battalion = get_battalion_spreadsheet(general->battalion_type);

    sheet->title = general_sheet_type_name(general->battalion_type);

    stat_sheet_row(sheet, localized(TEXT_HEALTH_PER_MAN), "%.0f", (double)battalion.hp);
    stat_sheet_row(sheet, localized(TEXT_MORALE), "%.0f", (double)battalion.morale);
    stat_sheet_row(sheet, localized(TEXT_STAMINA), "%.0f", (double)battalion.fatigue);
    stat_sheet_row(sheet, localized(TEXT_SPEED), "%.0f", (double)battalion.speed);
    stat_sheet_row(sheet, localized(TEXT_MELEE_ATTACK), "%.0f", (double)battalion.meele_attack);
    stat_sheet_row(sheet, localized(TEXT_MELEE_DEFENSE), "%.0f", (double)battalion.meele_defense);
    stat_sheet_row(sheet, localized(TEXT_STRENGTH), "%.0f", (double)battalion.strength);
    stat_sheet_row(sheet, localized(TEXT_ARMOR), "%.0f", (double)battalion.armor);
    stat_sheet_row(sheet, localized(TEXT_RANGE), "%.0f", (double)battalion.range);
    stat_sheet_row(sheet, localized(TEXT_CHARGE_BONUS), "%.0f", (double)battalion.charge_bonus);
    stat_sheet_row(sheet, localized(TEXT_ATTACK_SPEED), "%.2f", (double)battalion.attack_speed);
    stat_sheet_row(sheet, localized(TEXT_GENERAL_HEALTH), "%d", general->hp);
    stat_sheet_row(sheet, localized(TEXT_GENERAL_ATTACK), "%d", general->base_meele_attack);

    if (battalion.is_shielded) stat_sheet_chip(sheet, localized(TEXT_SHIELDED), ui_color_text);
    if (battalion.is_ranged) stat_sheet_chip(sheet, localized(TEXT_RANGED), ui_color_text);
    if (battalion.is_large) stat_sheet_chip(sheet, localized(TEXT_LARGE), ui_color_text);
    if (battalion.is_armor_piercing) stat_sheet_chip(sheet, localized(TEXT_ARMOR_PIERCING), ui_color_text);
    if (battalion.is_anti_large) stat_sheet_chip(sheet, localized(TEXT_ANTI_LARGE), ui_color_text);

}
