// lang_test — 7.15: the interface language tables (English key -> translation), escapes and fallbacks.
#include <cstdio>
#include <cstring>

#include "ui_style.hpp"

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main(int argc, char** argv) {
    const char* path = "lang_test_tmp.txt";
    FILE* f = fopen(path, "wb");
    if (!f) return 2;
    fputs("Bags\tBolsas\nSell \tVender \nLine\\nBreak\tLinea\\nRota\nOnly here\tSolo aqui\n"
          "You gain %s experience.\tGanas %s de experiencia.\n[%s] says: %s\t[%s] dice: %s\n", f);
    fclose(f);

    ui::g_lang = ui::kLangSpanish;
    CHECK(ui::loadLanguageTable(path), "table loaded");
    CHECK(!strcmp(ui::tr("Bags", "Сумки"), "Bolsas"), "Spanish lookup");
    CHECK(!strcmp(ui::tr("Sell ", "Продать "), "Vender "), "a trailing space is kept (got '%s')", ui::tr("Sell ", ""));
    CHECK(!strcmp(ui::tr("Line\nBreak", ""), "Linea\nRota"), "escaped newline");
    CHECK(!strcmp(ui::tr("Not translated", "fallback"), "Not translated"), "missing key falls back to English");
    CHECK(ui::trText("Bags") == "Bolsas", "trText uses the table");
    CHECK(ui::trText("You gain 123 experience.") == "Ganas 123 de experiencia.", "trText template from the table (%s)",
          ui::trText("You gain 123 experience.").c_str());
    CHECK(ui::trText("[Ana] says: hola") == "[Ana] dice: hola", "trText chat-prefix template from the table");
    ui::setLanguage(0);
    CHECK(!strcmp(ui::tr("Bags", "Сумки"), "Bags"), "English");
    CHECK(ui::trText("You gain 5 experience.") == "You gain 5 experience.", "English trText is identity");
    // Brazilian Portuguese is language index 5, announced to the server as ptBR
    CHECK(ui::kLangCount == 6 && ui::kLangPortuguese == 5, "ptBR index");
    CHECK(!strcmp(ui::languageCode(5), "ptBR"), "ptBR code (%s)", ui::languageCode(5));
    CHECK(!strcmp(ui::languageName(5), "Português (BR)"), "ptBR name (%s)", ui::languageName(5));
    ui::setLanguage(5);
    CHECK(ui::g_lang == 5, "setLanguage keeps ptBR even with no table file here");
    CHECK(!strcmp(ui::tr("Bags", "Сумки"), "Bags"), "no ptBR table -> English fallback");
    ui::setLanguage(99);
    CHECK(ui::g_lang == 5, "language index clamps to ptBR");
    // Russian built-ins: result texts, templates, chat prefixes, tooltip scaffolding, ": " tails
    ui::setLanguage(1);
    CHECK(ui::trText("That is already being used") == "Это уже используется", "cast result text in Russian");
    CHECK(ui::trText("You cannot equip another bag of that type") == "Нельзя надеть ещё одну сумку этого типа",
          "inventory result text in Russian");
    CHECK(ui::trText("You gain 123 experience.") == "Получено опыта: 123.", "template capture (%s)",
          ui::trText("You gain 123 experience.").c_str());
    CHECK(ui::trText("[Ana] says: oi") == "[Ana] говорит: oi", "chat prefix template");
    CHECK(ui::trText("Requires Level 12") == "Требуется уровень: 12", "tooltip template");
    CHECK(ui::trText("Use: Restores health") == "Использование: Restores health", "tooltip prefix, server text kept");
    CHECK(ui::trText("Fireball: Out of range") == "Fireball: Слишком далеко", "known tail after ': '");
    CHECK(ui::trText("login refused: incorrect password") == "вход отклонён: неверный пароль", "login error template");
    CHECK(ui::trText("Some server line nobody knows") == "Some server line nobody knows", "unknown line stays English");
    ui::setLanguage(0);
    remove(path);
    if (argc > 1) {
        ui::g_lang = ui::kLangSpanish;
        CHECK(ui::loadLanguageTable(argv[1]), "the bundled Spanish file loads");
        CHECK(!strcmp(ui::tr("Bags", ""), "Bolsas"), "bundled: Bags -> Bolsas");
        CHECK(!strcmp(ui::tr("Quests", ""), "Misiones"), "bundled: Quests -> Misiones");
    }
    std::printf("%d ok, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
