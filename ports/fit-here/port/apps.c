/* MorseOS on the Fit-Here: the apps in the menu (lt716 generates this from bundle.ini). */
#include "mos.h"

extern const mos_app_t app_face;
extern const mos_app_t app_info;
extern const mos_app_t app_practice;

const mos_entry_t mos_entries[] = {
    {"", "QUADRANTE", &app_face},
    {"MENU", "INFO", &app_info},
    {"STRUMENTI", "PRATICA", &app_practice},
};
const int mos_entry_count = sizeof(mos_entries) / sizeof(mos_entries[0]);
