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
    fputs("Bags\tBolsas\nSell \tVender \nLine\\nBreak\tLinea\\nRota\nOnly here\tSolo aqui\nCancel\tCancelarTabla\n", f);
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
    // globalstrings.txt: a fallback under the language table (the table wins, gaps are filled),
    // only for the file's own language, and never a value with a % placeholder.
    const char* gpath = "globalstrings_test_tmp.txt";
    f = fopen(gpath, "wb");
    if (!f) return 2;
    fputs("# globalstrings.txt: KEY<TAB>value from Interface/FrameXML/GlobalStrings.lua (locale esES); escapes\n"
          "CANCEL\tCancelarGS\nAMMO\tMunici\xc3\xb3n\nQUANTITY\tCantidad\nQUEST\t|cffffd200Misi\xc3\xb3n|r\n"
          "LEVEL\tNivel %d\nERR_OUT_OF_RANGE\tFuera de alcance\nSOME_RAW\tRaw\\ttab\n", f);
    fclose(f);
    CHECK(ui::loadGlobalStrings(gpath), "globalstrings loaded");
    CHECK(ui::globalStringsCount() == 7, "raw entries counted (got %d)", ui::globalStringsCount());
    CHECK(!strcmp(ui::tr("Cancel", ""), "CancelarTabla"), "the language table wins over globalstrings (got '%s')", ui::tr("Cancel", ""));
    CHECK(!strcmp(ui::tr("Ammo", ""), "Munici\xc3\xb3n"), "a table gap is filled from globalstrings (got '%s')", ui::tr("Ammo", ""));
    CHECK(!strcmp(ui::tr("Quantity:", ""), "Cantidad"), "mapped key with a colon in our text");
    CHECK(!strcmp(ui::tr("Quest", ""), "Misi\xc3\xb3n"), "colour codes stripped (got '%s')", ui::tr("Quest", ""));
    CHECK(!strcmp(ui::tr("Level", ""), "Level"), "a %% placeholder value never fills");
    CHECK(ui::trText("Out of range") == "Fuera de alcance", "trText exact fallback");
    CHECK(ui::globalString("SOME_RAW") && !strcmp(ui::globalString("SOME_RAW"), "Raw\ttab"), "raw lookup by key, unescaped");
    CHECK(ui::globalString("NO_SUCH_KEY") == nullptr, "raw lookup miss");
    CHECK(!ui::loadGlobalStrings("globalstrings_absent_tmp.txt"), "absent globalstrings: no file, no failure");
    CHECK(!strcmp(ui::tr("Ammo", ""), "Munici\xc3\xb3n"), "absent file leaves the loaded fallback alone");
    f = fopen(gpath, "wb");
    if (!f) return 2;
    fputs("# globalstrings.txt: KEY<TAB>value (locale deDE); escapes\nAMMO\tMunition\n", f);
    fclose(f);
    CHECK(ui::loadGlobalStrings(gpath), "another language's globalstrings loads");
    CHECK(!strcmp(ui::tr("Ammo", ""), "Ammo"), "but does not fill a Spanish interface (got '%s')", ui::tr("Ammo", ""));
    CHECK(ui::globalString("AMMO") && !strcmp(ui::globalString("AMMO"), "Munition"), "raw lookup still works");
    remove(gpath);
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
    // companion dialogue + offline server lines (kExactOffline / kTemplateOffline, machine-translated)
    CHECK(ui::trText("[Party] [Mira]: Strength and honor, brother.") == "[Группа] [Mira]: Сила и честь, брат.",
          "companion dialogue capture in Russian (%s)", ui::trText("[Party] [Mira]: Strength and honor, brother.").c_str());
    CHECK(ui::trText("Mira - level 12 warrior, tank: following and fighting, 87% health") ==
              "Mira - уровень 12 воин, танк: следует и сражается, 87% здоровья",
          "companion line template, %%%% health (%s)",
          ui::trText("Mira - level 12 warrior, tank: following and fighting, 87% health").c_str());
    CHECK(ui::trText("Companion hired: 1/1") == "Спутник нанят: 1/1", "Basics objective counter in Russian");
    CHECK(ui::trText("Well done, Bob. You lead them well.") == "Молодец, Bob. Вы хорошо их ведёте.",
          "Basics quest text keeps the name");
    ui::setLanguage(0);
    remove(path);
    if (argc > 1) {
        ui::g_lang = ui::kLangSpanish;
        CHECK(ui::loadLanguageTable(argv[1]), "the bundled Spanish file loads");
        CHECK(!strcmp(ui::tr("Bags", ""), "Bolsas"), "bundled: Bags -> Bolsas");
        CHECK(!strcmp(ui::tr("Quests", ""), "Misiones"), "bundled: Quests -> Misiones");
        CHECK(ui::trText("[Party] [Mira]: Strength and honor, brother.") == "[Grupo] [Mira]: Fuerza y honor, hermano.",
              "bundled: companion dialogue in Spanish (%s)",
              ui::trText("[Party] [Mira]: Strength and honor, brother.").c_str());
        CHECK(ui::trText("Companion hired: 1/1") == "Compañero contratado: 1/1", "bundled: Basics counter in Spanish");
    }
    std::printf("%d ok, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
