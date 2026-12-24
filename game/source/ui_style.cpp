#include "ui_style.hpp"
#include "../../common/save_paths.h"   // datapaths: lang tables live with the chosen version's packs

#include <stdio.h>
#include <string.h>

#include <unordered_map>
#include <utility>
#include <vector>

// The platform's text-entry dialog (the Vita IME behind the login screens) follows the interface
// language: setLanguage tells it, weakly, so PC tests linking ui_style alone need no stub.
extern "C" __attribute__((weak)) void compatSetImeLanguage(int lang);

namespace ui {

int g_lang = 0;   // 6.20: English by default (0), also in the main menu

namespace {
const char* const kLangCodes[kLangCount] = {"enUS", "ruRU", "esES", "deDE", "frFR", "ptBR"};
const char* const kLangNames[kLangCount] = {"English", "Русский", "Español", "Deutsch", "Français", "Português (BR)"};
std::unordered_map<std::string, std::string> g_tr;
void rebuildTemplates();   // below, with trText
std::unordered_map<std::string, std::string> g_global;    // globalstrings.txt by GlobalStrings key (raw values)
std::unordered_map<std::string, std::string> g_fallback;  // curated GlobalStrings values by our English tr() key
int g_loadedLang = -1;

std::string unescape(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        const char c = s[++i];
        if (c == 'n') o += '\n';
        else if (c == 't') o += '\t';
        else if (c == 'r') o += '\r';
        else if (c >= '0' && c <= '9') {   // \ddd (globalstrings.txt control characters)
            int v = c - '0';
            for (int n = 1; n < 3 && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9'; ++n) v = v * 10 + (s[++i] - '0');
            o += (char)(v & 0xFF);
        } else o += c;
    }
    return o;
}

bool loadLangFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    g_tr.clear();
    char line[4096];
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        char* tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        g_tr.emplace(unescape(line), unescape(tab + 1));
    }
    fclose(f);
    rebuildTemplates();
    return true;
}

// The GlobalStrings keys whose text this interface actually shows, mapped to the English key tr() / trText()
// look up. A key the client's file does not have (or whose value carries a %s placeholder) simply never
// fills anything, so an entry here can only help; the first key listed for an English text wins.
struct GlobalKey { const char* key; const char* en; };
const GlobalKey kGlobalKeys[] = {
    {"CANCEL", "Cancel"}, {"ACCEPT", "Accept"}, {"CLOSE", "Close"}, {"OKAY", "Okay"}, {"YES", "Yes"}, {"NO", "No"},
    {"CONTINUE", "Continue"}, {"DELETE", "Delete"}, {"APPLY", "Apply"}, {"SAVE", "Save"}, {"CREATE", "Create"},
    {"REMOVE", "Remove"}, {"ADD", "Add"}, {"CLEAR", "Clear"}, {"OPEN", "Open"}, {"USE", "Use"}, {"READ", "Read"},
    {"EQUIP", "Equip"}, {"SPLIT", "Split"}, {"MOVE", "Move"}, {"LEARN", "Learn"}, {"REPAIR", "Repair"},
    {"INVITE", "Invite"}, {"INSPECT", "Inspect"}, {"DUEL", "Duel"}, {"FOLLOW", "Follow"}, {"ABANDON", "Abandon"},
    {"COMPLETE", "Complete"}, {"NAME", "Name"}, {"ITEM", "Item"}, {"RANK", "Rank"}, {"QUANTITY", "Quantity:"},
    {"SPELLBOOK_ABILITIES_BUTTON", "Spellbook"}, {"TALENTS_BUTTON", "Talents"}, {"TALENTS", "Talents"},
    {"QUESTLOG_BUTTON", "Quest log"}, {"SOCIAL_BUTTON", "Social"}, {"QUESTS_LABEL", "Quests"}, {"QUEST", "Quest"},
    {"SKILLS", "Skills"}, {"REPUTATION", "Reputation"}, {"EQUIPMENT", "Equipment"}, {"CHARACTER_BUTTON", "Characters"},
    {"GROUP", "Group"}, {"GUILD", "Guild"}, {"PARTY", "Party"}, {"RAID", "Raid"}, {"FRIENDS", "Friends"},
    {"IGNORE", "Ignore"}, {"WHO", "Who"}, {"CHANNELS", "Channels"}, {"EMOTES", "Emotes"}, {"ADD_FRIEND", "Add friend"},
    {"LEAVE_PARTY", "Leave party"}, {"SAY", "Say"}, {"YELL", "Yell"}, {"WHISPER", "Whisper"},
    {"COMBAT", "Combat"}, {"CHAT", "Chat"}, {"MESSAGE", "Message"}, {"SYSTEM", "System"}, {"ZONE", "Zone"},
    {"TARGET", "Target"}, {"LEVEL", "Level"}, {"ARMOR", "Armor"}, {"DAMAGE", "Damage"}, {"DEFENSE", "Defense"},
    {"BLOCK", "Block"}, {"DODGE", "Dodge"}, {"PARRY", "Parry"}, {"ATTACK", "Attack"}, {"ATTACK_POWER", "Attack power"},
    {"DURABILITY", "Durability"}, {"PASSIVE", "Passive"}, {"GOLD", "Gold"}, {"AMMO", "Ammo"},
    {"BAG_NAME_BACKPACK", "Backpack"}, {"KEYRING", "Keyring"}, {"PET", "Pet"}, {"DISMISS_PET", "Dismiss"},
    {"RENAME_PET", "Rename"}, {"ABANDON_PET", "Abandon"},
    {"BUY", "Buy"}, {"SELL", "Sell"}, {"BANK", "Bank"}, {"TRADE", "Trade"}, {"BID", "Bid"}, {"BROWSE", "Browse"},
    {"LOOT_NEED", "Need"}, {"LOOT_GREED", "Greed"}, {"PASS", "Pass"}, {"LOOT_ROLL", "Loot roll"},
    {"MALE", "Male"}, {"FEMALE", "Female"}, {"RACE", "Race"}, {"CLASS", "Class"},
    {"FACTION_ALLIANCE", "Alliance"}, {"FACTION_HORDE", "Horde"}, {"REALM", "Realm"}, {"PASSWORD", "Password"},
    {"ACCOUNT_NAME", "Account Name"}, {"LOGIN", "Login"}, {"QUIT", "Quit"}, {"LANGUAGE", "Language"},
    {"CAMERA_LABEL", "Camera"}, {"ENTER_WORLD", "Enter World"}, {"CREATE_NEW_CHARACTER", "Create New Character"},
    {"ERR_OUT_OF_RANGE", "Out of range"}, {"ERR_SPELL_OUT_OF_RANGE", "Out of range"},
    {"ERR_INV_FULL", "Inventory is full"}, {"ERR_NOT_ENOUGH_MANA", "Not enough mana"},
    {"ERR_NOT_ENOUGH_RAGE", "Not enough rage"}, {"ERR_NOT_ENOUGH_ENERGY", "Not enough energy"},
    {"ERR_SPELL_COOLDOWN", "Spell is not ready yet"}, {"ERR_ABILITY_COOLDOWN", "Ability is not ready yet"},
    {"ERR_ITEM_COOLDOWN", "Item is not ready yet"}, {"ERR_QUEST_LOG_FULL", "Your quest log is full."},
    {"ERR_TRADE_CANCELLED", "Trade cancelled."}, {"ERR_TRADE_COMPLETE", "Trade complete."},
    {"ERR_MAIL_SENT", "Mail sent."}, {"ERR_INVALID_TARGET", "Invalid target"},
    {"DECLINE", "Decline"}, {"ALL", "All"}, {"NONE", "none"}, {"BACK", "Back"}, {"TRADE_SKILLS", "Crafting"},
    {"LOOT", "Loot"}, {"MAIL_LABEL", "Mail"}, {"TRAINER", "Trainer"}, {"STACK_SPLIT", "Split"},
};

// A GlobalStrings value fit to show as a plain label: colour codes (|cffxxxxxx ... |r) stripped, and
// rejected when it still carries markup or a % placeholder (those need arguments we do not have).
bool plainGlobalValue(const std::string& raw, std::string& out) {
    out.clear();
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] != '|') { out += raw[i]; continue; }
        if (i + 1 < raw.size() && raw[i + 1] == 'r') { ++i; continue; }
        if (i + 9 < raw.size() && raw[i + 1] == 'c') { i += 9; continue; }   // |c + 8 hex digits
        return false;   // a hyperlink / texture / escaped pipe: not a plain label
    }
    return !out.empty() && out.find('%') == std::string::npos;
}

bool localeMatchesUi(const std::string& fileLocale) {
    if (fileLocale.empty() || fileLocale == "auto") return true;   // no locale recorded: the file was placed by hand
    const std::string ui = kLangCodes[g_lang >= 0 && g_lang < kLangCount ? g_lang : 0];
    if (fileLocale == ui) return true;
    const bool fileEs = fileLocale == "esES" || fileLocale == "esMX";
    return fileEs && ui == "esES";   // the two Spanish clients share one interface table
}
}  // namespace

bool loadLanguageTable(const char* path) { return loadLangFile(path); }

bool loadGlobalStrings(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    g_global.clear();
    g_fallback.clear();
    std::string fileLocale;
    char line[8192];
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (line[0] == '#') {   // the converter's header: "... (locale deDE); ..."
            const char* at = strstr(line, "(locale ");
            if (at) {
                at += 8;
                const char* end = at;
                while (*end && *end != ')' && *end != ' ' && *end != ';') ++end;
                fileLocale.assign(at, end);
            }
            continue;
        }
        char* tab = strchr(line, '\t');
        if (!tab) continue;
        *tab = 0;
        g_global[line] = unescape(tab + 1);   // a repeated key: the last value, as in Lua
    }
    fclose(f);
    if (!localeMatchesUi(fileLocale)) return true;   // another language's file: raw lookups only, no UI fallback
    for (const GlobalKey& gk : kGlobalKeys) {
        if (g_fallback.count(gk.en)) continue;
        auto it = g_global.find(gk.key);
        if (it == g_global.end()) continue;
        std::string value;
        if (plainGlobalValue(it->second, value) && value != gk.en) g_fallback.emplace(gk.en, value);
    }
    return true;
}

const char* globalString(const char* key) {
    auto it = g_global.find(key);
    return it == g_global.end() ? nullptr : it->second.c_str();
}
int globalStringsCount() { return (int)g_global.size(); }

void setLanguage(int lang) {
    if (lang < 0) lang = 0;
    if (lang >= kLangCount) lang = kLangCount - 1;
    g_lang = lang;
    if (compatSetImeLanguage) compatSetImeLanguage(lang);
    if (lang == g_loadedLang) return;
    g_loadedLang = lang;
    g_tr.clear();
    rebuildTemplates();
    g_global.clear();
    g_fallback.clear();
    loadGlobalStrings(datapaths::dataFile("globalstrings.txt").c_str());   // absent: no fallback, nothing breaks
    if (lang <= 1) return;
    char path[128];
    if (loadLangFile(datapaths::dataFile(std::string("lang_") + kLangCodes[lang] + ".txt").c_str())) return;
    snprintf(path, sizeof path, "romfs:/lang_%s.txt", kLangCodes[lang]);
    loadLangFile(path);   // no file: English texts, the chosen language is kept in pad.txt
}

const char* languageCode(int lang) { return lang >= 0 && lang < kLangCount ? kLangCodes[lang] : kLangCodes[0]; }
namespace { unsigned g_installedLangs = (1u << kLangCount) - 1; }
void setInstalledLanguages(unsigned mask) { g_installedLangs = mask ? mask : (1u << kLangCount) - 1; }
bool languageDataInstalled(int lang) { return lang >= 0 && lang < kLangCount && (g_installedLangs & (1u << lang)); }
int nextInstalledLanguage(int lang) {
    for (int i = 1; i <= kLangCount; ++i) { int n = (lang + i) % kLangCount; if (languageDataInstalled(n)) return n; }
    return lang;
}
const char* languageName(int lang) { return lang >= 0 && lang < kLangCount ? kLangNames[lang] : kLangNames[0]; }

const char* tr(const char* en, const char* ru) {
    if (g_lang == 1) return ru;
    if (g_lang <= 0) return en;
    auto it = g_tr.find(en);   // the language table wins; globalstrings.txt only fills its gaps
    if (it != g_tr.end()) return it->second.c_str();
    auto fb = g_fallback.find(en);
    return fb == g_fallback.end() ? en : fb->second.c_str();
}

uint32_t qualityColor(uint32_t q) {
    switch (q) {
        case 0: return hudRgba(157, 157, 157);
        case 1: return hudRgba(255, 255, 255);
        case 2: return hudRgba(30, 255, 0);
        case 3: return hudRgba(0, 140, 255);
        case 4: return hudRgba(190, 90, 255);
        case 5: return hudRgba(255, 128, 0);
        default: return kText;
    }
}

uint32_t classColor(uint32_t cls) {
    switch (cls) {
        case 1: return hudRgba(199, 156, 110);
        case 2: return hudRgba(245, 140, 186);
        case 3: return hudRgba(171, 212, 115);
        case 4: return hudRgba(255, 245, 105);
        case 5: return hudRgba(255, 255, 255);
        case 7: return hudRgba(0, 112, 222);
        case 8: return hudRgba(105, 204, 240);
        case 9: return hudRgba(148, 130, 201);
        case 11: return hudRgba(255, 125, 10);
        default: return hudRgba(180, 180, 180);
    }
}

uint32_t powerColor(uint8_t type) {
    switch (type) {
        case 1: return hudRgba(220, 40, 40);
        case 2: return hudRgba(220, 130, 40);
        case 3: return hudRgba(240, 225, 40);
        default: return hudRgba(50, 100, 245);
    }
}

const char* className(uint32_t cls) {
    switch (cls) {
        case 1: return tr("Warrior", "Воин");
        case 2: return tr("Paladin", "Паладин");
        case 3: return tr("Hunter", "Охотник");
        case 4: return tr("Rogue", "Разбойник");
        case 5: return tr("Priest", "Жрец");
        case 7: return tr("Shaman", "Шаман");
        case 8: return tr("Mage", "Маг");
        case 9: return tr("Warlock", "Чернокнижник");
        case 11: return tr("Druid", "Друид");
        default: return "";
    }
}

// ------------------------------------------------------------------ session / result lines (trText)
// The network layer writes its lines in English; they are translated here, where they are shown.
// Three kinds of key, all with the English text as the key (the lang_<code>.txt tables use the same
// keys, so a table entry for any of these wins for its language):
//   exact    - the whole line ("You are dead.")
//   template - the line with %s where a name / number / item goes ("You gain %s experience."); the
//              captures are substituted into the translation in order, so word order may change
//   prefix   - a known opening plus the server's own rest ("Quest accepted: " + title)
// A line none of them knows stays English (server / player text is never guessed at), except that a
// known exact tail after ": " is translated ("Fireball: Out of range" -> the reason in our language).
namespace {
struct Pair { const char* en; const char* ru; };
static const Pair kExact[] = {
    {"No target", "Нет цели"}, {"Loot", "Обыскать"},
    {"Talk", "Говорить"}, {"Quest", "Задание"},
    {"Buy", "Купить"}, {"Train", "Учиться"},
    {"Open", "Открыть"}, {"Use", "Использовать"},
    {"Mail", "Почта"}, {"Bank", "Банк"},
    {"Auction", "Аукцион"}, {"Fly", "Полёт"},
    {"Herb", "Собрать"}, {"Mine", "Добыть"},
    {"Pick", "Взломать"}, {"Requires Herbalism", "Нужно травничество"},
    {"Requires Mining", "Нужно горное дело"}, {"Requires Lockpicking", "Нужно умение взлома"},
    {"Requires a key", "Нужен ключ"}, {"You can't open that", "Это не открыть"},
    {"Too far away", "Слишком далеко"}, {"You are too far away", "Вы слишком далеко"},
    {"You are too far away to loot that corpse", "Слишком далеко, чтобы обыскать"}, {"Nothing to loot", "Нечего добыть"},
    {"It is hostile to you", "Он враждебен к вам"}, {"Ghosts can only talk to spirit healers", "Призрак может говорить только с целителем душ"},
    {"You are dead (release your spirit first)", "Вы мертвы (сначала освободите дух)"}, {"Your bags are full.", "Ваши сумки полны."},
    {"You don't have enough money.", "Недостаточно денег."}, {"Trade cancelled.", "Обмен отменён."},
    {"Trade complete.", "Обмен завершён."}, {"Mail sent.", "Письмо отправлено."},
    {"You have new mail.", "У вас новое письмо."}, {"Auction created.", "Лот выставлен."},
    {"Auction cancelled.", "Лот снят."}, {"Bid accepted.", "Ставка принята."},
    {"You take a flight.", "Вы отправляетесь в полёт."}, {"New flight path discovered!", "Открыт новый маршрут полёта!"},
    {"You have no talent points.", "Нет очков талантов."}, {"You need the talent before it first.", "Сначала изучите предыдущий талант."},
    {"You already know every rank of that talent.", "Все ранги таланта уже изучены."}, {"You bought a bank slot.", "Ячейка банка куплена."},
    {"You are already there.", "Вы уже здесь."}, {"You haven't learned that flight path yet.", "Этот маршрут ещё не открыт."},
    {"There is no flight path to that destination.", "Туда нет маршрута."}, {"Your bid is too low.", "Ставка слишком мала."},
    {"You cannot bid on your own auction.", "Нельзя делать ставку на свой лот."}, {"Unequip it first.", "Сначала снимите предмет."},
    {"You are already trading.", "Вы уже торгуете."}, {"Whom to send it to?", "Кому отправить?"},
    {"A letter needs a subject.", "У письма должна быть тема."}, {"You don't have enough money (postage is 30c).", "Недостаточно денег (почтовый сбор 30м)."},
    {"Choose a reward first.", "Сначала выберите награду."}, {"Choose a reward first (tap it)", "Сначала выберите награду (нажмите на неё)"},
    {"Your target is dead", "Ваша цель мертва"}, {"You cannot attack that target", "Эту цель нельзя атаковать"},
    {"Already casting", "Уже произносится"}, {"You are dead.", "Вы мертвы."},
    {"You are alive again.", "Вы снова живы."}, {"Friend added", "Друг добавлен"},
    {"Friend removed", "Друг удалён"}, {"Player not found", "Игрок не найден"},
    {"Player ignored", "Игрок в списке игнора"}, {"No longer ignored", "Игрок убран из игнора"},
    {"Already on your friend list", "Уже в списке друзей"}, {"Trade declined", "Обмен отклонён"},
    {"That player is busy", "Игрок занят"}, {"Trade target is too far away", "Игрок слишком далеко"},
    {"Your corpse could not be found.", "Ваше тело не найдено."}, {"This vendor has nothing to sell.", "Торговцу нечего продать."},
    {"Nothing to repair.", "Нечего чинить."}, {"Your quest log is full.", "Журнал заданий полон."},
    {"That item is sold out.", "Товар распродан."}, {"No recent enemy", "Нет недавнего врага"},
    {"Your target has no target", "У вашей цели нет цели"}, {"Target a player first", "Сначала выберите игрока"},
    {"Binding cancelled", "Привязка отменена"}, {"You are dead", "Вы мертвы"},
    {"You have no target", "Нет цели"}, {"Invalid target", "Неверная цель"},
    {"Out of range", "Слишком далеко"}, {"Not enough mana", "Недостаточно маны"},
    {"Not enough rage", "Недостаточно ярости"}, {"Not enough energy", "Недостаточно энергии"},
    {"Not enough focus", "Недостаточно концентрации"}, {"Spell is not ready yet", "Заклинание ещё не готово"},
    {"Ability is not ready yet", "Способность ещё не готова"}, {"Item is not ready yet", "Предмет ещё не готов"},
    {"Another action is in progress", "Выполняется другое действие"}, {"Interrupted", "Прервано"},
    {"You are facing the wrong way", "Вы смотрите не в ту сторону"}, {"You must be standing", "Нужно встать"},
    {"Inventory is full", "Инвентарь полон"}, {"That bag is full", "Сумка полна"},
    {"Out of ammo", "Нет боеприпасов"}, {"Target not in line of sight", "Цель вне поля зрения"},
    {"Can't do that while moving", "Нельзя делать это на ходу"}, {"You can't do that yet", "Пока нельзя"},
    {"You can't carry any more of those items", "Больше таких предметов не унести"}, {"You can't carry any more of those items.", "Больше таких предметов не унести."},
    {"You can't learn that yet.", "Пока нельзя изучить."}, {"You don't have permission to loot that corpse.", "Вы не можете обыскать это тело."},
    {"You are too far away to loot that corpse.", "Слишком далеко, чтобы обыскать."}, {"You cannot loot that.", "Это нельзя обыскать."},
    {"Someone is already looting that corpse.", "Тело уже обыскивают."}, {"You must be facing the corpse to loot it.", "Повернитесь к телу, чтобы обыскать."},
    {"You need to be standing up to loot something!", "Чтобы обыскать, нужно встать!"}, {"Target is friendly", "Цель дружественна"},
    {"Target is hostile", "Цель враждебна"}, {"Target needs to be in front of you", "Цель должна быть перед вами"},
    {"You must be in front of your target", "Встаньте перед целью"}, {"Target too close", "Цель слишком близко"},
    {"You are already in a duel", "Вы уже участвуете в дуэли"}, {"You decline the duel.", "Вы отказались от дуэли."},
    {"The duel was cancelled.", "Дуэль отменена."}, {"Empty slot", "Пустая ячейка"},
    {"You are in combat", "Вы в бою"}, {"You are already at full Health", "Ваше здоровье уже полное"},
    {"You are already at full power", "Ваша энергия уже полная"}, {"That creature is already being tamed", "Это существо уже приручают"},
    {"You already control a charmed creature", "Вы уже управляете очарованным существом"}, {"You already control a summoned creature", "Вы уже управляете призванным существом"},
    {"Already open", "Уже открыто"}, {"A more powerful spell is already active", "Более сильное заклинание уже действует"},
    {"Autotrack interrupted", "Автовыбор прерван"}, {"Target can't be charmed", "Цель нельзя очаровать"},
    {"Item cannot be disenchanted", "Предмет нельзя распылить"}, {"There are no gems in this", "Здесь нет самоцветов"},
    {"Target is tapped", "Цель уже занята другим игроком"}, {"You can't start a duel while invisible", "Нельзя начать дуэль, будучи невидимым"},
    {"You can't start a duel while stealthed", "Нельзя начать дуэль в незаметности"}, {"You are too close to enemies", "Вы слишком близко к врагам"},
    {"Can't do that while charmed", "Нельзя делать это под очарованием"}, {"That is already being used", "Это уже используется"},
    {"Can't do that while confused", "Нельзя делать это в замешательстве"}, {"Dont report", "Не сообщать"},
    {"Must have the proper item equipped", "Нужен подходящий предмет в экипировке"}, {"Must have the right weapon equipped", "Нужно подходящее оружие в экипировке"},
    {"Must have the right weapon in the main hand", "Нужно подходящее оружие в правой руке"}, {"Must have the right item in the off hand", "Нужен подходящий предмет в левой руке"},
    {"Internal error", "Внутренняя ошибка"}, {"Fizzled", "Заклинание не удалось"},
    {"Can't do that while fleeing", "Нельзя делать это в бегстве"}, {"That food's level is not high enough for your pet", "Уровень этой еды слишком низок для вашего питомца"},
    {"Target is too high level", "Уровень цели слишком высок"}, {"Hunger satiated", "Голод утолён"},
    {"Immune", "Невосприимчивость"}, {"Item is already enchanted", "Предмет уже зачарован"},
    {"Item is gone", "Предмет исчез"}, {"Tried to enchant an item that didn't exist", "Попытка зачаровать несуществующий предмет"},
    {"You are not high enough level", "Ваш уровень недостаточно высок"}, {"Target is too low level", "Уровень цели слишком низок"},
    {"Skill not high enough", "Навык недостаточно высок"}, {"Your weapon hand is empty", "Ваша рука с оружием пуста"},
    {"Ammo needs to be in the paper doll ammo slot before it can be fired", "Боеприпасы должны лежать в ячейке боеприпасов, чтобы стрелять"}, {"Requires an ammo pouch", "Нужен подсумок для боеприпасов"},
    {"Requires exotic ammo", "Нужны особые боеприпасы"}, {"No path available", "Нет доступного пути"},
    {"You must be behind your target", "Встаньте позади цели"}, {"Your cast didn't land in fishable water", "Поплавок не попал в воду, где есть рыба"},
    {"You can't use that here", "Здесь это использовать нельзя"}, {"You are not in control of your actions", "Вы не контролируете свои действия"},
    {"Spell not learned", "Заклинание не изучено"}, {"You are mounted", "Вы верхом"},
    {"You are in flight", "Вы в полёте"}, {"You are on a transport", "Вы на транспорте"},
    {"You are in shapeshift form", "Вы в облике зверя"}, {"You must be standing to do that", "Нужно встать, чтобы сделать это"},
    {"You can only use this on an object you own", "Это можно использовать только на своём предмете"}, {"Tried to enchant a trade item, but not trading", "Попытка зачаровать предмет обмена вне обмена"},
    {"You have to be unsheathed to do that!", "Сначала достаньте оружие!"}, {"Can't cast as ghost", "Призрак не может колдовать"},
    {"No charges remain", "Зарядов не осталось"}, {"You haven't selected a champion", "Вы не выбрали чемпиона"},
    {"That ability requires combo points", "Для этой способности нужны очки серии"}, {"Dueling isn't allowed here", "Здесь дуэли запрещены"},
    {"Not enough endurance", "Недостаточно выносливости"}, {"There aren't any fish here", "Здесь нет рыбы"},
    {"Can't use items while shapeshifted", "В облике зверя предметами пользоваться нельзя"}, {"You can't mount here", "Здесь нельзя сесть верхом"},
    {"You do not have a pet", "У вас нет питомца"}, {"Not enough power", "Недостаточно энергии"},
    {"Nothing to dispel", "Нечего рассеивать"}, {"Nothing to steal", "Нечего украсть"},
    {"Cannot use while swimming", "Нельзя использовать во время плавания"}, {"Can only use during the day", "Можно использовать только днём"},
    {"Can only use indoors", "Можно использовать только в помещении"}, {"Can only use while mounted", "Можно использовать только верхом"},
    {"Can only use during the night", "Можно использовать только ночью"}, {"Can only use outside", "Можно использовать только на улице"},
    {"Must be in the right form", "Нужен правильный облик"}, {"You must be in stealth mode", "Нужно быть в незаметности"},
    {"Can only use while swimming", "Можно использовать только во время плавания"}, {"Can't use that ability while pacified", "Нельзя использовать эту способность в умиротворении"},
    {"You are possessed", "Вы одержимы"}, {"Reagents", "Нужны реагенты"},
    {"You need to be in a certain area", "Нужно находиться в определённой области"}, {"Requires a spell focus nearby", "Рядом нужен фокус заклинаний"},
    {"You are unable to move", "Вы не можете двигаться"}, {"Can't do that while silenced", "Нельзя делать это под немотой"},
    {"You have already learned the spell", "Вы уже изучили это заклинание"}, {"The spell is not available to you", "Это заклинание вам недоступно"},
    {"Can't do that while stunned", "Нельзя делать это в оглушении"}, {"Target is in combat", "Цель в бою"},
    {"Target is currently dueling", "Цель сейчас участвует в дуэли"}, {"Target is too enraged to be charmed", "Цель слишком разъярена, чтобы её очаровать"},
    {"The target can't be in combat", "Цель не должна быть в бою"}, {"Can't target players", "Нельзя выбирать игроков целью"},
    {"Target is alive", "Цель жива"}, {"Target is not in your party", "Цель не в вашей группе"},
    {"Creature must be looted first", "Сначала обыщите существо"}, {"Target is not a player", "Цель не является игроком"},
    {"No pockets to pick", "Карманы пусты"}, {"Target has no weapons equipped", "У цели нет оружия в экипировке"},
    {"Creature is not skinnable", "С этого существа нельзя снять шкуру"}, {"Thirst satiated", "Жажда утолена"},
    {"You have too many of that item already", "У вас уже слишком много таких предметов"}, {"Totems", "Нужны тотемы"},
    {"Not enough training points", "Недостаточно очков обучения"}, {"Failed attempt", "Попытка не удалась"},
    {"Target needs to be behind you", "Цель должна быть позади вас"}, {"Your pet doesn't like that food", "Вашему питомцу не нравится эта еда"},
    {"Can't cast while fatigued", "Нельзя колдовать в изнеможении"}, {"Target must be in this instance", "Цель должна быть в этом подземелье"},
    {"Can't cast while trading", "Нельзя колдовать во время обмена"}, {"Target is not in your party or raid group", "Цель не в вашей группе или рейде"},
    {"Cannot disenchant while looting", "Нельзя распылять во время обыска"}, {"Cannot prospect while looting", "Нельзя просеивать во время обыска"},
    {"Prospect need more", "Для просеивания нужно больше руды"}, {"Target is currently in free-for-all PvP combat", "Цель сейчас в бою «каждый сам за себя»"},
    {"There are no nearby corpses to eat", "Рядом нет тел, которые можно съесть"}, {"Can only use in battlegrounds", "Можно использовать только на полях боя"},
    {"Target is not a ghost", "Цель не является призраком"}, {"Your pet can't learn any more skills", "Ваш питомец не может выучить больше навыков"},
    {"You can't use the new item", "Вы не можете использовать новый предмет"}, {"The weather isn't right for that", "Погода для этого не подходит"},
    {"You can't do that while you are immune", "Нельзя делать это, будучи невосприимчивым"}, {"Can't do that right now", "Сейчас это сделать нельзя"},
    {"Maximum play time exceeded", "Превышено максимальное время игры"}, {"Your reputation isn't high enough", "Ваша репутация недостаточно высока"},
    {"Your skill is not high enough", "Ваш навык недостаточно высок"}, {"Unknown reason", "Неизвестная причина"},
    {"You must reach a higher level to use that", "Чтобы использовать это, нужен более высокий уровень"}, {"You lack the skill to use that", "Вам не хватает навыка, чтобы использовать это"},
    {"That item doesn't go in that slot", "Этот предмет не подходит в эту ячейку"}, {"Can't put non-empty bags in other bags", "Непустые сумки нельзя класть в другие сумки"},
    {"Can't trade equipped bags", "Надетые сумки нельзя передавать"}, {"Only ammo can go there", "Туда можно класть только боеприпасы"},
    {"You do not have the required proficiency for that item", "У вас нет нужного умения для этого предмета"}, {"No equipment slot is available for that item", "Для этого предмета нет свободной ячейки экипировки"},
    {"You can never use that item", "Вы никогда не сможете использовать этот предмет"}, {"Cannot equip that with a two-handed weapon", "Нельзя надеть это с двуручным оружием"},
    {"You cannot dual-wield", "Вы не можете сражаться двумя оружиями"}, {"That item doesn't go in that container", "Этот предмет не помещается в эту сумку"},
    {"This item cannot stack", "Этот предмет не складывается в стопку"}, {"This item cannot be equipped", "Этот предмет нельзя надеть"},
    {"These items can't be swapped", "Эти предметы нельзя поменять местами"}, {"That slot is empty", "Эта ячейка пуста"},
    {"The item was not found", "Предмет не найден"}, {"You can't drop a soulbound item", "Персональный предмет нельзя выбросить"},
    {"Tried to split more than number in stack", "Попытка разделить больше, чем есть в стопке"}, {"Couldn't split those items", "Не удалось разделить эти предметы"},
    {"Missing reagent", "Не хватает реагента"}, {"You don't have enough money", "Недостаточно денег"},
    {"Not a bag", "Это не сумка"}, {"You can only do that with empty bags", "Это можно делать только с пустыми сумками"},
    {"You don't own that item", "Этот предмет вам не принадлежит"}, {"You can only equip one quiver", "Можно надеть только один колчан"},
    {"You must purchase that bag slot first", "Сначала купите эту ячейку для сумки"}, {"You are too far away from a bank", "Вы слишком далеко от банка"},
    {"Item is locked", "Предмет заблокирован"}, {"You are stunned", "Вы оглушены"},
    {"You can't do that when you're dead", "Мёртвым это делать нельзя"}, {"You can't do that right now", "Сейчас это сделать нельзя"},
    {"Internal bag error", "Внутренняя ошибка сумки"}, {"You can only equip one bolt pouch", "Можно надеть только один подсумок для болтов"},
    {"You can only equip one ammo pouch", "Можно надеть только один подсумок для боеприпасов"}, {"Stackable cant be wrapped", "Складывающиеся предметы нельзя завернуть"},
    {"Equipped cant be wrapped", "Надетые предметы нельзя завернуть"}, {"Wrapped cant be wrapped", "Завернутые предметы нельзя завернуть ещё раз"},
    {"Bound cant be wrapped", "Персональные предметы нельзя завернуть"}, {"Unique cant be wrapped", "Уникальные предметы нельзя завернуть"},
    {"Bags cant be wrapped", "Сумки нельзя завернуть"}, {"Already looted", "Уже обыскано"},
    {"Your bank is full", "Ваш банк полон"}, {"That item is currently sold out", "Этот предмет распродан"},
    {"That object is busy", "Этот объект занят"}, {"None", "Нет"},
    {"You can't do that while in combat", "Нельзя делать это в бою"}, {"You can't do that while disarmed", "Нельзя делать это без оружия"},
    {"You don't have the required rank for that item", "У вас нет нужного звания для этого предмета"}, {"You don't have the required reputation for that item", "У вас нет нужной репутации для этого предмета"},
    {"You cannot equip another bag of that type", "Нельзя надеть ещё одну сумку этого типа"}, {"You can't loot that item now", "Сейчас этот предмет обыскать нельзя"},
    {"You can't loot anything while stunned!", "В оглушении обыскивать нельзя!"}, {"Your target has already had its pockets picked.", "Карманы вашей цели уже обчищены."},
    {"You can't do that while shapeshifted.", "В облике зверя это делать нельзя."}, {"Friend list error", "Ошибка списка друзей"},
    {"Your friend list is full", "Ваш список друзей полон"}, {"You cannot be your own friend", "Нельзя добавить в друзья самого себя"},
    {"That player is of the other faction", "Этот игрок из другой фракции"}, {"Your ignore list is full", "Ваш список игнора полон"},
    {"You cannot ignore yourself", "Нельзя игнорировать самого себя"}, {"Already ignored", "Уже в списке игнора"},
    {"Internal guild error", "Внутренняя ошибка гильдии"}, {"You are already in a guild", "Вы уже в гильдии"},
    {"That player is already in a guild", "Этот игрок уже в гильдии"}, {"You have been invited to a guild already", "Вас уже пригласили в гильдию"},
    {"That player has already been invited", "Этот игрок уже приглашён"}, {"Invalid guild name", "Неверное название гильдии"},
    {"That name is taken", "Это название уже занято"}, {"You lack the permission", "У вас нет разрешения"},
    {"You are not in a guild", "Вы не в гильдии"}, {"That player is not in your guild", "Этот игрок не в вашей гильдии"},
    {"Not allied", "Не союзник"}, {"Rank too high", "Звание слишком высокое"},
    {"Rank too low", "Звание слишком низкое"}, {"The guild has been disbanded.", "Гильдия распущена."},
    {"Your party is full.", "Ваша группа полна."}, {"You aren't in a party.", "Вы не в группе."},
    {"You are not the party leader.", "Вы не лидер группы."}, {"Target is not part of your alliance.", "Цель не входит в ваш союз."},
    {"Only the party leader can reset the dungeons.", "Сбрасывать подземелья может только лидер группы."}, {"An instance has been reset.", "Подземелье сброшено."},
    {"Cannot reset an instance: there are players still inside.", "Нельзя сбросить подземелье: внутри ещё есть игроки."}, {"Cannot reset an instance: a member is offline.", "Нельзя сбросить подземелье: участник не в сети."},
    {"Cannot reset an instance: a member is zoning in.", "Нельзя сбросить подземелье: участник входит в зону."}, {"You leave the group.", "Вы покинули группу."},
    {"You joined a party.", "Вы присоединились к группе."}, {"You have been removed from the group.", "Вас исключили из группы."},
    {"Your group has been disbanded.", "Ваша группа распущена."}, {"Your pet is dead", "Ваш питомец мёртв"},
    {"Your pet has nothing to attack", "Вашему питомцу некого атаковать"}, {"Your pet can't attack that target", "Ваш питомец не может атаковать эту цель"},
    {"Your pet can't find a path to the target", "Ваш питомец не может найти путь к цели"}, {"Invalid creature", "Неверное существо"},
    {"You have too many pets", "У вас слишком много питомцев"}, {"That creature already has an owner", "У этого существа уже есть хозяин"},
    {"That creature is not tameable", "Это существо нельзя приручить"}, {"You already have a pet", "У вас уже есть питомец"},
    {"You cannot tame creatures", "Вы не можете приручать существ"}, {"You do not have a pet to call (it ran away, was abandoned or is in the stable)", "Вам некого призвать (питомец сбежал, отпущен или в стойле)"},
    {"Internal pet error", "Внутренняя ошибка питомца"}, {"That creature is too high level", "Уровень этого существа слишком высок"},
    {"Your pet is dead: use Revive Pet", "Ваш питомец мёртв: используйте «Воскрешение питомца»"}, {"Your pet is not dead", "Ваш питомец не мёртв"},
    {"Unknown taming error", "Неизвестная ошибка приручения"}, {"The stable master can't do that now", "Смотритель стойл сейчас не может это сделать"},
    {"Your pet has been stabled", "Ваш питомец помещён в стойло"}, {"Your pet has been taken out of the stable", "Ваш питомец забран из стойла"},
    {"You bought a stable slot", "Вы купили ячейку в стойле"}, {"You have no pet", "У вас нет питомца"},
    {"You do not know Dismiss Pet.", "Вы не знаете «Отпустить питомца»."}, {"Your pet cannot do that now", "Ваш питомец сейчас не может это сделать"},
    {"You cannot rename this pet", "Этого питомца нельзя переименовать"}, {"A pet's name has 2 to 12 letters.", "Имя питомца — от 2 до 12 букв."},
    {"A pet's name has letters only.", "В имени питомца только буквы."}, {"Your pet is unhappy and will run away! Feed it (Feed Pet).", "Ваш питомец несчастлив и сбежит! Покормите его («Кормление питомца»)."},
    {"Your pet is unhappy: feed it (Feed Pet).", "Ваш питомец несчастлив: покормите его («Кормление питомца»)."}, {"That pet name is not allowed.", "Такое имя питомца запрещено."},
    {"Your pet was unhappy for too long and has run away.", "Ваш питомец слишком долго был несчастлив и сбежал."}, {"You are not high enough level for that quest.", "Ваш уровень недостаточно высок для этого задания."},
    {"Inventory is full.", "Инвентарь полон."}, {"That quest is not available to your race.", "Это задание недоступно вашей расе."},
    {"You can only be on one timed quest at a time.", "Одновременно можно выполнять только одно задание на время."}, {"You are already on that quest.", "Вы уже выполняете это задание."},
    {"Duplicate item found.", "Найден дубликат предмета."}, {"You don't have the required items with you. Check storage.", "У вас с собой нет нужных предметов. Проверьте хранилище."},
    {"You don't have enough money for that quest.", "У вас недостаточно денег для этого задания."}, {"You don't meet the requirements for that quest.", "Вы не отвечаете требованиям этого задания."},
    {"You haven't finished that quest yet.", "Вы ещё не закончили это задание."}, {"Trade target not found", "Цель обмена не найдена"},
    {"You can't trade with the other faction", "Нельзя торговать с другой фракцией"}, {"That player is ignoring you", "Этот игрок вас игнорирует"},
    {"You can't trade while stunned", "Нельзя торговать в оглушении"}, {"That player is stunned", "Этот игрок оглушён"},
    {"You can't trade while dead", "Нельзя торговать мёртвым"}, {"That player is dead", "Этот игрок мёртв"},
    {"You are logging out", "Вы выходите из игры"}, {"That player is logging out", "Этот игрок выходит из игры"},
    {"Trade failed", "Обмен не удался"}, {"That item is already offered.", "Этот предмет уже предложен."},
    {"Set a starting bid.", "Укажите начальную ставку."}, {"The buyout must not be below the bid.", "Цена выкупа не должна быть ниже ставки."},
    {"Take it off first.", "Сначала снимите предмет."}, {"The merchant doesn't want that item.", "Торговец не хочет этот предмет."},
    {"This merchant cannot repair.", "Этот торговец не ремонтирует."}, {"You already know that.", "Вы уже это знаете."},
    {"You can't learn that.", "Вы не можете это изучить."}, {"You can't make this place your home.", "Это место нельзя сделать домом."},
    {"This inn is now your home.", "Эта таверна теперь ваш дом."}, {"You can't buy more bank slots.", "Больше ячеек банка купить нельзя."},
    {"You are not at a banker.", "Вы не у банкира."}, {"You are a ghost: return to your corpse or talk to a spirit healer.", "Вы призрак: вернитесь к телу или поговорите с целителем душ."},
    {"You have died. Release your spirit to return as a ghost.", "Вы погибли. Освободите дух, чтобы вернуться призраком."}, {"Resurrection failed.", "Воскрешение не удалось."},
    {"Your equipment has lost durability.", "Ваше снаряжение потеряло прочность."}, {"(guild window: not supported yet)", "(окно гильдии: пока не поддерживается)"},
    {"You can't read that.", "Это нельзя прочитать."}, {"You can't cancel that.", "Это нельзя отменить."},
    {"There is no one to reply to.", "Некому отвечать."}, {"You are not in any channel (/join Name).", "Вы не состоите ни в одном канале (/join Имя)."},
    {"Usage: /roll [min] max", "Использование: /roll [мин] макс"}, {"Usage: /roll [min] max (1 .. 1000000)", "Использование: /roll [мин] макс (1 .. 1000000)"},
    {"Usage: /promote Name", "Использование: /promote Имя"}, {"Server shutdown cancelled.", "Выключение сервера отменено."},
    {"Server restart cancelled.", "Перезапуск сервера отменён."}, {"You cannot speak to members of the opposing faction.", "Нельзя говорить с членами враждебной фракции."},
    {"You cannot chat right now: your chat is restricted.", "Сейчас писать нельзя: чат ограничен."}, {"Ambiguous player name.", "Неоднозначное имя игрока."},
    {"You are saved to this instance.", "Вы сохранены в этом подземелье."}, {"No fish are hooked.", "Рыба не клюёт."},
    {"Your fish got away!", "Рыба сорвалась!"}, {"Loot: nothing", "Добыча: ничего"},
    {"Invalid channel name.", "Неверное название канала."}, {"The number of messages that can be sent to this channel is limited, please wait to send another message.", "Число сообщений в этот канал ограничено, подождите перед следующим."},
    {"bad server address", "неверный адрес сервера"}, {"bad realm address", "неверный адрес мира"},
    {"connection lost", "соединение потеряно"}, {"server closed the connection", "сервер закрыл соединение"},
    {"timed out waiting for the login server", "истекло время ожидания сервера входа"}, {"timed out waiting for the world server", "истекло время ожидания игрового сервера"},
    {"unexpected reply to logon challenge", "неожиданный ответ на запрос входа"}, {"unexpected reply to logon proof", "неожиданный ответ на подтверждение входа"},
    {"unexpected reply to realm list", "неожиданный ответ со списком миров"}, {"the account needs a PIN/authenticator, not supported yet", "учётной записи нужен PIN/аутентификатор, пока не поддерживается"},
    {"no random source", "нет источника случайности"}, {"invalid SRP parameters from server", "неверные параметры SRP от сервера"},
    {"server proof mismatch (wrong server?)", "подтверждение сервера не совпало (не тот сервер?)"}, {"corrupt packet header", "повреждён заголовок пакета"},
    {"logged out", "вы вышли из игры"}, {"account banned", "учётная запись заблокирована"},
    {"unknown account", "неизвестная учётная запись"}, {"incorrect password", "неверный пароль"},
    {"account already online", "учётная запись уже в сети"}, {"no game time", "нет оплаченного времени игры"},
    {"server busy", "сервер занят"}, {"client version not accepted (try the other Protocol setting: 1.12 / Turtle 1.18)", "версия клиента не принята (попробуйте другую настройку протокола: 1.12 / Turtle 1.18)"},
    {"client needs an update", "клиенту нужно обновление"}, {"account suspended", "учётная запись приостановлена"},
    {"access denied", "доступ запрещён"}, {"login failed", "вход не удался"},
    {"Creating character...", "Создание персонажа..."}, {"Character created", "Персонаж создан"},
    {"Error creating character", "Ошибка создания персонажа"}, {"Character creation failed", "Создание персонажа не удалось"},
    {"That name is unavailable", "Это имя недоступно"}, {"Creation of that race and/or class is currently disabled", "Создание этой расы и/или класса сейчас отключено"},
    {"You cannot have characters of both factions on a PvP realm", "На PvP-сервере нельзя иметь персонажей обеих фракций"}, {"The server has reached its character limit", "Сервер достиг предела персонажей"},
    {"You already have the maximum number of characters", "У вас уже максимальное число персонажей"}, {"The server is currently queued", "На сервере сейчас очередь"},
    {"Only players who have characters on this realm may create here", "Создавать здесь могут только игроки с персонажами на этом сервере"}, {"Enter a name for your character", "Введите имя персонажа"},
    {"Names must be at least 2 characters long", "Имена должны быть не короче 2 символов"}, {"Names must be no more than 12 characters long", "Имена должны быть не длиннее 12 символов"},
    {"Names can only contain letters", "Имена могут содержать только буквы"}, {"Names must contain only one language", "Имена должны быть на одном языке"},
    {"That name contains mature language", "Это имя содержит ненормативную лексику"}, {"You cannot use an apostrophe", "Апостроф использовать нельзя"},
    {"You can only have one apostrophe", "Можно использовать только один апостроф"}, {"You cannot use the same letter three times consecutively", "Нельзя использовать одну букву три раза подряд"},
    {"You cannot use spaces in names", "В именах нельзя использовать пробелы"}, {"Character deleted", "Персонаж удалён"},
    {"Character deletion failed", "Удаление персонажа не удалось"}, {"Character is locked for transfer", "Персонаж заблокирован для переноса"},
    {"auth failed", "проверка не удалась"}, {"rejected", "отклонено"},
    {"bad server proof", "неверное подтверждение сервера"}, {"realm unavailable", "мир недоступен"},
    {"system error", "системная ошибка"}, {"version mismatch", "несоответствие версий"},
    {"session expired", "сеанс истёк"}, {"server shutting down", "сервер выключается"},
    {"already logging in", "вход уже выполняется"}, {"banned", "заблокировано"},
    {"already online", "уже в сети"}, {"database busy", "база данных занята"},
    {"suspended", "приостановлено"}, {"refused", "отказано"},
    {"Export: no character in the world yet.", "Экспорт: персонажа в мире ещё нет."}, {"Export: flight paths are not in it - open any flight master once and export again.", "Экспорт: маршрутов полёта в нём нет — откройте любого распорядителя полётов и экспортируйте снова."},
    {"Export: cannot write the file.", "Экспорт: не удалось записать файл."}, {"Export: the file was written but could not be listed in index.txt.", "Экспорт: файл записан, но не удалось добавить его в index.txt."},
    {"Chat: /s /y /p /g /o /raid /rw /e text, /w Name text, /r text, /1 .. /9 text", "Чат: /s /y /p /g /o /raid /rw /e текст, /w Имя текст, /r текст, /1 .. /9 текст"}, {"Channels: /join Name [password], /leave Name, /chatlist [N], /cinvite N Name, /ckick N Name, /cban N Name, /cmod N Name", "Каналы: /join Имя [пароль], /leave Имя, /chatlist [N], /cinvite N Имя, /ckick N Имя, /cban N Имя, /cmod N Имя"},
    {"Offline: /export (save this character for the offline mode), /dbg help (offline test commands: fly noclip speed tele skill rep mount fall home kit)", "Офлайн: /export (сохранить персонажа для офлайн-режима), /dbg help (офлайн-команды: fly noclip speed tele skill rep mount fall home kit)"}, {"Info: /who [text], /roll [max], /emotes, /afk [text], /dnd [text]", "Инфо: /who [текст], /roll [макс], /emotes, /afk [текст], /dnd [текст]"},
    {"Social: /friend Name, /unfriend Name, /ignore Name, /unignore Name, /invite Name, /uninvite Name, /leaveparty, /promote Name, /resetinstances", "Общение: /friend Имя, /unfriend Имя, /ignore Имя, /unignore Имя, /invite Имя, /uninvite Имя, /leaveparty, /promote Имя, /resetinstances"}, {"Guild: /ginvite Name, /gquit, /groster. Other: /target Name, /duel, /sit /stand /sleep", "Гильдия: /ginvite Имя, /gquit, /groster. Прочее: /target Имя, /duel, /sit /stand /sleep"},
    {"(the server does not know this item)", "(сервер не знает этот предмет)"}, {"Binds when picked up", "Персональный при поднятии"},
    {"Binds when equipped", "Персональный при надевании"}, {"Binds when used", "Персональный при использовании"},
    {"Quest Item", "Предмет задания"}, {"Quest item", "Предмет задания"},
    {"Unique", "Уникальный"}, {"This Item Begins a Quest", "Этот предмет начинает задание"},
    {"Locked", "Заперто"}, {"Right Click to Open", "Нажмите, чтобы открыть"},
    {"<Right Click to Read>", "<Нажмите, чтобы прочитать>"}, {"No sell price", "Не продаётся"},
    {"Heirloom - You cannot take this item.", "Наследие — этот предмет взять нельзя."}, {"Head", "Голова"},
    {"Neck", "Шея"}, {"Shoulder", "Плечи"},
    {"Shirt", "Рубашка"}, {"Chest", "Грудь"},
    {"Waist", "Пояс"}, {"Legs", "Ноги"},
    {"Feet", "Ступни"}, {"Wrist", "Запястья"},
    {"Hands", "Кисти рук"}, {"Finger", "Палец"},
    {"Trinket", "Аксессуар"}, {"One-Hand", "Одноручное"},
    {"Off Hand", "Левая рука"}, {"Ranged", "Дальний бой"},
    {"Back", "Спина"}, {"Two-Hand", "Двуручное"},
    {"Bag", "Сумка"}, {"Tabard", "Гербовая накидка"},
    {"Main Hand", "Правая рука"}, {"Held In Off-hand", "Левая рука"},
    {"Ammo", "Боеприпасы"}, {"Thrown", "Метательное"},
    {"Quiver", "Колчан"}, {"Relic", "Реликвия"},
    {"Backpack", "Рюкзак"}, {"Axe", "Топор"},
    {"Bow", "Лук"}, {"Gun", "Ружьё"},
    {"Mace", "Булава"}, {"Polearm", "Древковое"},
    {"Sword", "Меч"}, {"Staff", "Посох"},
    {"Fist Weapon", "Кистевое оружие"}, {"Dagger", "Кинжал"},
    {"Spear", "Копьё"}, {"Crossbow", "Арбалет"},
    {"Wand", "Жезл"}, {"Fishing Pole", "Удочка"},
    {"Cloth", "Ткань"}, {"Leather", "Кожа"},
    {"Plate", "Латы"}, {"Buckler", "Баклер"},
    {"Shield", "Щит"}, {"Libram", "Манускрипт"},
    {"Idol", "Идол"}, {"Totem", "Тотем"},
    {"Poor", "Низкое"}, {"Common", "Обычное"},
    {"Uncommon", "Необычное"}, {"Rare", "Редкое"},
    {"Epic", "Эпическое"}, {"Legendary", "Легендарное"},
    {"Artifact", "Артефакт"}, {"Mana", "Мана"},
    {"Health", "Здоровье"}, {"Agility", "Ловкость"},
    {"Strength", "Сила"}, {"Intellect", "Интеллект"},
    {"Spirit", "Дух"}, {"Stamina", "Выносливость"},
    {"Holy", "Свет"}, {"Fire", "Огонь"},
    {"Nature", "Природа"}, {"Frost", "Лёд"},
    {"Shadow", "Тьма"}, {"Arcane", "Тайная магия"},
    {"Rage", "Ярость"}, {"Focus", "Концентрация"},
    {"Energy", "Энергия"}, {"Happiness", "Счастье"},
    {"Someone", "Кто-то"}, {"You", "Вы"},
    {"your target", "ваша цель"}, {"Your victim", "Ваша жертва"},
    {"You cannot carry that", "Вы не можете это нести"}, {"You cannot send mail to yourself", "Нельзя отправить письмо самому себе"},
    {"Recipient not found", "Получатель не найден"}, {"You can't send mail to the other faction", "Нельзя отправлять почту другой фракции"},
    {"The recipient's mailbox is full", "Почтовый ящик получателя полон"}, {"The mail could not be sent", "Письмо не удалось отправить"},
    {"Fatigue", "Изнеможение"}, {"Breath", "Дыхание"}, {"Feign Death", "Притвориться мёртвым"},
    {"Catch", "Поймать"}, {"Reel in", "Подсечь"},
    {"Use the companion Gear menu instead", "Используйте меню снаряжения спутников"},
    {"Close", "Закрыть"}, {"Read", "Читать"}, {"Skin", "Снять шкуру"},
    {"Only the dead can speak to a spirit healer", "С целителем душ могут говорить только мёртвые"},
};
static const Pair kTemplate[] = {
    {"Repaired for %s.", "Ремонт: %s."}, {"You need %s points in this tree first.", "Сначала нужно %s очков в этой ветке."},
    {"[%s] says: %s", "[%s] говорит: %s"}, {"[%s] yells: %s", "[%s] кричит: %s"},
    {"[%s] whispers: %s", "[%s] шепчет: %s"}, {"To [%s]: %s", "Кому [%s]: %s"},
    {"[Party] [%s]: %s", "[Группа] [%s]: %s"}, {"[Raid] [%s]: %s", "[Рейд] [%s]: %s"},
    {"[Raid Warning] [%s]: %s", "[Предупреждение рейду] [%s]: %s"}, {"[Guild] [%s]: %s", "[Гильдия] [%s]: %s"},
    {"[Officer] [%s]: %s", "[Офицеры] [%s]: %s"}, {"%s is Away from Keyboard", "%s отошёл от клавиатуры"},
    {"%s is Away from Keyboard: %s", "%s отошёл от клавиатуры: %s"}, {"%s is Do Not Disturb", "%s просит не беспокоить"},
    {"%s is Do Not Disturb: %s", "%s просит не беспокоить: %s"}, {"%s is ignoring you.", "%s вас игнорирует."},
    {"You receive loot: [%s].", "Вы получаете добычу: [%s]."}, {"You receive loot: [%s]x%s.", "Вы получаете добычу: [%s]x%s."},
    {"You receive item: [%s].", "Вы получаете предмет: [%s]."}, {"You receive item: [%s]x%s.", "Вы получаете предмет: [%s]x%s."},
    {"You create: [%s].", "Вы создаёте: [%s]."}, {"You create: [%s]x%s.", "Вы создаёте: [%s]x%s."},
    {"Your share of the loot is %s.", "Ваша доля добычи: %s."}, {"You loot %s.", "Добыча: %s."},
    {"You passed on: [%s]", "Вы отказались от: [%s]"}, {"%s passed on: [%s]", "%s отказался от: [%s]"},
    {"You have selected Need for: [%s]", "Вы выбрали «Нужно» для: [%s]"}, {"You have selected Greed for: [%s]", "Вы выбрали «Не откажусь» для: [%s]"},
    {"%s has selected Need for: [%s]", "%s выбрал «Нужно» для: [%s]"}, {"%s has selected Greed for: [%s]", "%s выбрал «Не откажусь» для: [%s]"},
    {"Need Roll - %s for [%s] by %s", "Бросок «Нужно» — %s за [%s]: %s"}, {"Greed Roll - %s for [%s] by %s", "Бросок «Не откажусь» — %s за [%s]: %s"},
    {"You won: [%s]", "Вы выиграли: [%s]"}, {"%s won: [%s]", "%s выиграл: [%s]"},
    {"You won: [%s] (Need %s)", "Вы выиграли: [%s] («Нужно» %s)"}, {"You won: [%s] (Greed %s)", "Вы выиграли: [%s] («Не откажусь» %s)"},
    {"%s won: [%s] (Need %s)", "%s выиграл: [%s] («Нужно» %s)"}, {"%s won: [%s] (Greed %s)", "%s выиграл: [%s] («Не откажусь» %s)"},
    {"You gain %s experience.", "Получено опыта: %s."}, {"%s dies, you gain %s experience.", "%s погибает, получено опыта: %s."},
    {"%s dies, you gain %s experience (+%s exp Rested bonus).", "%s погибает, получено опыта: %s (+%s бонус отдыха)."}, {"Discovered %s", "Открыто: %s"},
    {"Discovered %s: %s experience gained", "Открыто: %s, получено опыта: %s"}, {"%s %s hits %s for %s.", "%s: «%s» наносит %s урона: %s."},
    {"%s %s heals %s for %s.", "%s: «%s» лечит %s на %s."}, {"Reputation with %s increased by %s.", "Репутация с фракцией «%s» повысилась на %s."},
    {"Reputation with %s decreased by %s.", "Репутация с фракцией «%s» понизилась на %s."}, {"You are now %s with %s.", "Теперь вы — %s с фракцией «%s»."},
    {"You have been outbid on %s.", "Вашу ставку на %s перебили."}, {"You won an auction for %s.", "Вы выиграли аукцион: %s."},
    {"Your auction of %s sold.", "Ваш лот продан: %s."}, {"Your auction of %s got a bid.", "На ваш лот сделана ставка: %s."},
    {"Sold %s.", "Продано: %s."}, {"Sold %s for %s.", "Продано: %s за %s."},
    {"Bought %s for %s.", "Куплено: %s за %s."}, {"You must be level %s to learn that.", "Чтобы изучить это, нужен уровень %s."},
    {"You must reach level %s to use that item.", "Чтобы использовать этот предмет, нужен уровень %s."}, {"%s has come online.", "%s в сети."},
    {"%s has gone offline.", "%s не в сети."}, {"%s invites you to join %s.", "%s приглашает вас в гильдию «%s»."},
    {"%s declines your guild invitation.", "%s отклонил приглашение в гильдию."}, {"%s has joined the guild.", "%s вступил в гильдию."},
    {"%s has left the guild.", "%s покинул гильдию."}, {"%s has been kicked out of the guild by %s.", "%s исключён из гильдии игроком %s."},
    {"%s invites you to a group.", "%s приглашает вас в группу."}, {"%s declines your group invitation.", "%s отклонил приглашение в группу."},
    {"%s joins the party.", "%s присоединился к группе."}, {"%s leaves the party.", "%s покинул группу."},
    {"%s is now the group leader.", "%s теперь лидер группы."}, {"Cannot find '%s'.", "Не удалось найти «%s»."},
    {"%s is not in your party.", "%s не в вашей группе."}, {"%s is already in a group.", "%s уже в группе."},
    {"You have invited %s to join your group.", "Вы пригласили %s в свою группу."}, {"%s wants to resurrect you.", "%s хочет вас воскресить."},
    {"%s wants to trade with you.", "%s хочет с вами торговать."}, {"You have requested a duel with %s.", "Вы вызвали на дуэль: %s."},
    {"%s has challenged you to a duel.", "%s вызвал вас на дуэль."}, {"%s has fled from %s in a duel.", "%s сбежал от %s в дуэли."},
    {"%s has defeated %s in a duel.", "%s победил %s в дуэли."}, {"%s has fled from %s in a duel", "%s сбежал от %s в дуэли"},
    {"%s has defeated %s in a duel", "%s победил %s в дуэли"}, {"Following %s.", "Следование: %s."},
    {"You are no longer following %s.", "Вы больше не следуете за %s."}, {"%s is too far away to follow.", "%s слишком далеко, чтобы следовать."},
    {"%s is not on your friends list.", "%s нет в вашем списке друзей."}, {"%s is not on your ignore list.", "%s нет в вашем списке игнора."},
    {"No unit named '%s' in view.", "Существа с именем «%s» в поле зрения нет."}, {"Unknown command /%s (/help lists the commands, /emotes the emotes)", "Неизвестная команда /%s (/help — команды, /emotes — эмоции)"},
    {"Not in channel %s.", "Вы не в канале %s."}, {"Not in channel %s (/join Name first)", "Вы не в канале %s (сначала /join Имя)"},
    {"Ambiguous player name '%s'.", "Неоднозначное имя игрока «%s»."}, {"No player named '%s' is currently playing.", "Игрок «%s» сейчас не в игре."},
    {"%s is under attack!", "%s под атакой!"}, {"Server shutdown in %s.", "Выключение сервера через %s."},
    {"Server restart in %s.", "Перезапуск сервера через %s."}, {"The instance you are in will reset in %s hour(s).", "Подземелье, в котором вы находитесь, сбросится через %s ч."},
    {"The instance you are in will reset in %s minute(s).", "Подземелье, в котором вы находитесь, сбросится через %s мин."}, {"%s players total.", "Всего игроков: %s."},
    {"%s players total, %s shown.", "Всего игроков: %s, показано: %s."}, {"1 player total.", "Всего игроков: 1."},
    {"1 player total, %s shown.", "Всего игроков: 1, показано: %s."}, {"[%s] - Level %s %s %s", "[%s] — уровень %s, %s %s"},
    {"[%s] <%s> - Level %s %s %s", "[%s] <%s> — уровень %s, %s %s"}, {"%s roll %s (%s-%s)", "Ваш бросок: %s (%s-%s)"},
    {"%s rolls %s (%s-%s)", "%s бросает: %s (%s-%s)"}, {"Players in [%s. %s] (%s): %s", "Игроки в канале [%s. %s] (%s): %s"},
    {"Players in [%s] (%s): %s", "Игроки в канале [%s] (%s): %s"}, {"[%s] %s joined the channel.", "[%s] %s вошёл в канал."},
    {"[%s] %s left the channel.", "[%s] %s покинул канал."}, {"Joined Channel: [%s. %s]", "Вы вошли в канал: [%s. %s]"},
    {"Left Channel: [%s. %s]", "Вы покинули канал: [%s. %s]"}, {"Left Channel: [%s]", "Вы покинули канал: [%s]"},
    {"Wrong password for %s.", "Неверный пароль для канала %s."}, {"Not on channel %s.", "Вы не в канале %s."},
    {"Not a moderator of %s.", "Вы не модератор канала %s."}, {"[%s] Password changed by %s.", "[%s] Пароль изменён игроком %s."},
    {"[%s] Owner changed to %s.", "[%s] Владелец канала теперь %s."}, {"[%s] Player %s was not found.", "[%s] Игрок %s не найден."},
    {"[%s] You are not the channel owner.", "[%s] Вы не владелец канала."}, {"[%s] Channel owner is %s.", "[%s] Владелец канала: %s."},
    {"[%s] Channel announcements enabled by %s.", "[%s] Объявления канала включены игроком %s."}, {"[%s] Channel announcements disabled by %s.", "[%s] Объявления канала выключены игроком %s."},
    {"[%s] Channel moderation enabled by %s.", "[%s] Модерация канала включена игроком %s."}, {"[%s] Channel moderation disabled by %s.", "[%s] Модерация канала выключена игроком %s."},
    {"[%s] You do not have permission to speak.", "[%s] У вас нет права говорить."}, {"[%s] Player %s kicked by %s.", "[%s] Игрок %s исключён игроком %s."},
    {"[%s] You are banned from that channel.", "[%s] Вы забанены в этом канале."}, {"[%s] Player %s banned by %s.", "[%s] Игрок %s забанен игроком %s."},
    {"[%s] Player %s unbanned by %s.", "[%s] Игрок %s разбанен игроком %s."}, {"[%s] Player %s is not banned.", "[%s] Игрок %s не забанен."},
    {"[%s] Player %s is already on the channel.", "[%s] Игрок %s уже в канале."}, {"%s has invited you to join the channel '%s'.", "%s пригласил вас в канал «%s»."},
    {"Target is in the wrong alliance for %s.", "Цель из другого союза для канала %s."}, {"Wrong alliance for %s.", "Не тот союз для канала %s."},
    {"%s is not moderated.", "Канал %s не модерируется."}, {"[%s] You invited %s to join the channel.", "[%s] Вы пригласили %s в канал."},
    {"[%s] %s has been banned.", "[%s] %s забанен."}, {"[%s] Channel notice 0x%s.", "[%s] Уведомление канала 0x%s."},
    {"You do not know %s", "Вы не знаете: %s"}, {"You have learned a new spell: %s", "Изучено новое заклинание: %s"},
    {"You have learned a new spell: %s (%s)", "Изучено новое заклинание: %s (%s)"}, {"Quest accepted: %s", "Задание принято: %s"},
    {"%s (Complete)", "%s (выполнено)"}, {"%s failed.", "Задание провалено: %s."},
    {"%s failed: out of time.", "Задание провалено (время вышло): %s."}, {"login refused: %s", "вход отклонён: %s"},
    {"world server refused: %s", "игровой сервер отклонил вход: %s"}, {"the login server does not answer (%s s)", "сервер входа не отвечает (%s с)"},
    {"the realm does not answer (%s s)", "мир не отвечает (%s с)"}, {"character login failed (code %s)", "вход персонажа не удался (код %s)"},
    {"Guild error %s", "Ошибка гильдии %s"}, {"Exported %s (level %s) to saves/%s/%s. Start offline mode and it appears on the character screen.", "Экспортировано: %s (уровень %s) в saves/%s/%s. Запустите офлайн-режим — персонаж появится на экране выбора."},
    {"Unknown reason (%s)", "Неизвестная причина (%s)"}, {"Item %s", "Предмет %s"},
    {"Enchant %s", "Чары %s"}, {"%s Slot Bag", "Сумка на %s ячеек"},
    {"%s - %s Damage  Speed %s", "Урон: %s–%s  Скорость %s"}, {"(%s damage per second)", "(%s ед. урона в секунду)"},
    {"%s Armor", "Броня: %s"}, {"Durability %s / %s", "Прочность: %s / %s"},
    {"Requires Level %s", "Требуется уровень: %s"}, {"Sell price: %s", "Цена продажи: %s"},
    {"Enchant: %s", "Чары: %s"}, {"Enchant: %s (%s charge)", "Чары: %s (%s заряд)"},
    {"Enchant: %s (%s charges)", "Чары: %s (%s зарядов)"}, {"Enchant: %s (%s left)", "Чары: %s (осталось %s)"},
    {"Enchant: %s (%s charge, %s left)", "Чары: %s (%s заряд, осталось %s)"}, {"Enchant: %s (%s charges, %s left)", "Чары: %s (%s зарядов, осталось %s)"},
    {"Set: %s (%s/%s)", "Комплект: %s (%s/%s)"}, {"Set: %s (%s)", "Комплект: %s (%s)"},
    {"(%s) Set: %s", "(%s) Комплект: %s"}, {"[+] (%s) Set: %s", "[+] (%s) Комплект: %s"},
    {"[-] (%s) Set: %s", "[-] (%s) Комплект: %s"}, {"No game data found. Copy a classic conversion into ux0:data/wowvita/classic/ (or loose into ux0:data/wowvita/), or a Wrath one into ux0:data/wowvita/wrath/.", "Игровые данные не найдены. Скопируйте конвертацию Classic в ux0:data/wowvita/classic/ (или просто в ux0:data/wowvita/), а Wrath — в ux0:data/wowvita/wrath/."},
    {"The map pack in ux0:data/wowvita/ (map0.w3dp) is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Пакет карты в ux0:data/wowvita/ (map0.w3dp) есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."}, {"The map pack in ux0:data/wowvita/%s (map0.w3dp) is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Пакет карты в ux0:data/wowvita/%s (map0.w3dp) есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."},
    {"The pool pack in ux0:data/wowvita/ (common.w3dp) is there but cannot be read (%s).", "Общий пакет в ux0:data/wowvita/ (common.w3dp) есть, но не читается (%s)."}, {"The converted data in %s is from a game version this build does not know (tag %s).", "Конвертированные данные в %s — от версии игры, которую эта сборка не знает (метка %s)."},
    {"The test data here is from a game version this build does not know (tag %s).", "Тестовые данные здесь — от версии игры, которую эта сборка не знает (метка %s)."}, {"The test pack %s is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Тестовый пакет %s есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."},
    {"Replace the broken data with a complete conversion, or delete it and copy classic data into ux0:data/wowvita/classic/ or Wrath data into ux0:data/wowvita/wrath/.", "Замените повреждённые данные полной конвертацией или удалите их и скопируйте данные Classic в ux0:data/wowvita/classic/, а Wrath — в ux0:data/wowvita/wrath/."}, {"So %s is running instead.", "Поэтому запущена другая копия: %s."},
    {"The map pack in %s cannot be read (%s) and was ignored. Replace it with a complete conversion or delete it.", "Пакет карты в %s не читается (%s) и был пропущен. Замените его полной конвертацией или удалите."}, {"The pool pack loose in ux0:data/wowvita/ (common.w3dp) cannot be read (%s) and was ignored.", "Общий пакет в ux0:data/wowvita/ (common.w3dp) не читается (%s) и был пропущен."},
    {"Data in %s is from a game version this build does not know (tag %s) and was ignored.", "Данные в %s — от версии игры, которую эта сборка не знает (метка %s), и были пропущены."}, {"A test pack here is from a game version this build does not know (tag %s) and was ignored.", "Тестовый пакет здесь — от версии игры, которую эта сборка не знает (метка %s), и был пропущен."},
    {"A test pack here (%s) cannot be read and was ignored.", "Тестовый пакет здесь (%s) не читается и был пропущен."}, {"Your saved game version in ux0:data/wowvita/saves/game_version.txt could not be read (it must hold exactly \"classic\" or \"wrath\"), so it was ignored. Pick a version on the login screen, or edit/delete that file.", "Сохранённую версию игры в ux0:data/wowvita/saves/game_version.txt не удалось прочитать (там должно быть ровно «classic» или «wrath»), поэтому она пропущена. Выберите версию на экране входа или исправьте/удалите этот файл."},
    {"Your saved game version is %s, but this build cannot run it yet, so %s is running instead. To keep %s, pick it on the login screen; or edit/delete ux0:data/wowvita/saves/game_version.txt.", "Сохранённая версия игры — %s, но эта сборка пока не может её запустить, поэтому запущена %s. Чтобы сохранить %s, выберите её на экране входа или исправьте/удалите ux0:data/wowvita/saves/game_version.txt."}, {"Your saved game version is %s, but its data was not found, so %s is running instead. To keep %s, pick it on the login screen; or edit/delete ux0:data/wowvita/saves/game_version.txt.", "Сохранённая версия игры — %s, но её данные не найдены, поэтому запущена %s. Чтобы сохранить %s, выберите её на экране входа или исправьте/удалите ux0:data/wowvita/saves/game_version.txt."},
    {"Wrath of the Lich King data was found, but this build does not include Wrath support yet, so the Wrath button is disabled and Classic is running.", "Данные Wrath of the Lich King найдены, но эта сборка пока не поддерживает Wrath, поэтому кнопка Wrath отключена и запущена Classic."}, {"Classic data was found both loose in ux0:data/wowvita/ and in classic/. The loose copy is running and the classic/ copy is ignored; delete the loose packs to use the classic/ copy.", "Данные Classic найдены и в ux0:data/wowvita/, и в classic/. Запущена копия из корня, копия в classic/ пропущена; удалите пакеты из корня, чтобы использовать копию из classic/."},
    {"%s data was also found in %s and is ignored while the copy in %s is there; delete one copy to use the other.", "Данные %s также найдены в %s и пропускаются, пока там есть копия в %s; удалите одну копию, чтобы использовать другую."}, {"A saved file could not be moved into place: %s", "Не удалось переместить файл сохранения на место: %s"},
    {"%s could not be used: %s", "Не удалось использовать: %s (%s)"}, {"You are exhausted and lose %s health.", "Вы изнемогаете и теряете %s здоровья."},
    {"You are drowning and lose %s health.", "Вы тонете и теряете %s здоровья."}, {"You fall and lose %s health.", "Вы падаете и теряете %s здоровья."},
    {"You lose %s health for swimming in lava.", "Вы теряете %s здоровья, плавая в лаве."}, {"You lose %s health for swimming in slime.", "Вы теряете %s здоровья, плавая в слизи."},
    {"You suffer %s points of fire damage.", "Вы получаете %s урона от огня."}, {"%s is exhausted and loses %s health.", "%s изнемогает и теряет %s здоровья."},
    {"%s is drowning and loses %s health.", "%s тонет и теряет %s здоровья."}, {"%s falls and loses %s health.", "%s падает и теряет %s здоровья."},
    {"%s loses %s health for swimming in lava.", "%s теряет %s здоровья, плавая в лаве."}, {"%s loses %s health for swimming in slime.", "%s теряет %s здоровья, плавая в слизи."},
    {"%s suffers %s points of fire damage.", "%s получает %s урона от огня."}, {"%s (%s absorbed)", "%s (поглощено %s)"},
    {"%s (%s resisted)", "%s (сопротивление %s)"},
    {"Your corpse is %s yards away", "Ваше тело в %s м от вас"},
    {"You can resurrect in %s s", "Воскреснуть можно через %s с"},
};
static const Pair kPrefix[] = {
    {"Usage: ", "Использование: "}, {"Guild Message of the Day: ", "Сообщение дня гильдии: "},
    {"You receive loot: ", "Вы получаете добычу: "}, {"You receive item: ", "Вы получаете предмет: "},
    {"You create: ", "Вы создаёте: "}, {"Use: ", "Использование: "},
    {"Equip: ", "Если надето: "}, {"Chance on hit: ", "Шанс при ударе: "},
    {"Enchant: ", "Чары: "}, {"Sell price: ", "Цена продажи: "},
    {"Set: ", "Комплект: "}, {"[Server] ", "[Сервер] "},
    {"Pet: ", "Питомец: "}, {"login refused: ", "вход отклонён: "},
    {"world server refused: ", "игровой сервер отклонил вход: "}, {"You loot ", "Добыча: "},
    {"Following ", "Следование: "}, {"You are no longer following ", "Вы больше не следуете за "},
    {"You have requested a duel with ", "Вы вызвали на дуэль: "}, {"Quest accepted: ", "Задание принято: "},
    {"You have learned a new spell: ", "Изучено заклинание: "}, {"You gain ", "Получено "},
    {"Sold ", "Продано: "}, {"Bought ", "Куплено: "},
    {"Your corpse is ", "Ваше тело: "}, {"You can resurrect in ", "Воскрешение через "},
    {"Nothing to do with ", "Нечего делать с "}, {"None left: ", "Больше нет: "},
    {"Hotbar page ", "Страница панели "}, {"Bound to ", "Привязано: "},
    {"Cleared ", "Очищено: "}, {"Press a button (or tap a bar cell) for ", "Нажмите кнопку (или ячейку) для: "},
    {"You need ", "Нужно "},
};

bool isPlaceholder(const std::string& s, size_t i, size_t* len) {
    if (s[i] != '%' || i + 1 >= s.size()) return false;
    if (s[i + 1] == '%') { *len = 2; return true; }
    size_t j = i + 1;
    while (j < s.size() && strchr("-+ #0123456789.", s[j])) ++j;
    if (j >= s.size() || !strchr("sdiufxX", s[j])) return false;
    *len = j - i + 1;
    return true;
}

// Match text against a %s template; on success captures holds the substituted pieces and
// *literal is how much of the key was literal text (the most literal match wins).
bool matchTemplate(const std::string& key, const std::string& text, std::vector<std::string>* captures,
                   size_t* literal) {
    captures->clear();
    *literal = 0;
    size_t kp = 0, tp = 0;
    bool anyCapture = false;
    while (kp < key.size()) {
        size_t plen = 0;
        if (isPlaceholder(key, kp, &plen) && key[kp + 1] != '%') {
            anyCapture = true;
            const size_t next = kp + plen;
            if (next >= key.size()) {   // trailing capture takes the rest (but not nothing)
                if (tp >= text.size()) return false;
                captures->push_back(text.substr(tp));
                tp = text.size();
                kp = next;
                break;
            }
            // the literal run after the capture, up to the next placeholder
            size_t runEnd = next;
            size_t dummy = 0;
            while (runEnd < key.size() && !isPlaceholder(key, runEnd, &dummy)) ++runEnd;
            const std::string run = key.substr(next, runEnd - next);
            const size_t at = text.find(run, tp + 1);   // capture is never empty
            if (at == std::string::npos) return false;
            captures->push_back(text.substr(tp, at - tp));
            tp = at;
            kp = next;
            continue;
        }
        // literal character (%% is one literal %)
        const char kc = key[kp] == '%' ? '%' : key[kp];
        const size_t adv = key[kp] == '%' ? 2 : 1;
        if (tp >= text.size() || text[tp] != kc) return false;
        ++tp;
        kp += adv;
        ++*literal;
    }
    return anyCapture && tp == text.size() && *literal >= 4;
}

std::string applyTemplate(const std::string& trans, const std::vector<std::string>& captures) {
    std::string out;
    size_t used = 0;
    for (size_t i = 0; i < trans.size();) {
        size_t plen = 0;
        if (isPlaceholder(trans, i, &plen)) {
            if (trans[i + 1] == '%') { out += '%'; i += 2; continue; }
            if (used < captures.size()) out += captures[used++];
            else out += trans.substr(i, plen);   // a translation with more placeholders than the key: keep them visible
            i += plen;
            continue;
        }
        out += trans[i++];
    }
    return out;
}

// The loaded table's template entries, rebuilt whenever a table loads or clears.
std::vector<std::pair<std::string, std::string>> g_templates;
void rebuildTemplates() {
    g_templates.clear();
    for (const auto& kv : g_tr)
        if (kv.first.find('%') != std::string::npos) g_templates.push_back(kv);
}

std::string trLine(const std::string& en) {
    if (g_lang >= 2) {   // the loaded language table; lines it does not know stay English
        auto it = g_tr.find(en);
        if (it != g_tr.end()) return it->second;
        std::vector<std::string> caps, bestCaps;
        size_t lit = 0, bestLit = 0;
        auto fb = g_fallback.find(en);   // exact GlobalStrings matches only (no prefix guessing on these)
        if (fb != g_fallback.end()) return fb->second;
        // a known prefix ("You receive loot: ", "Your corpse: " ...) + the server's numbers / names
        const std::string* best = nullptr;
        for (const auto& kv : g_templates)
            if (matchTemplate(kv.first, en, &caps, &lit) && lit > bestLit) {
                best = &kv.second; bestLit = lit; bestCaps = caps;
            }
        if (best) {
            // a capture that is itself a known line (the login refusal reason, a class name) translates too
            for (std::string& c : bestCaps) {
                auto cap = g_tr.find(c);
                if (cap != g_tr.end()) c = cap->second;
            }
            return applyTemplate(*best, bestCaps);
        }
        const std::string* bestPre = nullptr;
        size_t bestPreLen = 0;
        for (const auto& kv : g_tr) {
            const std::string& k = kv.first;
            if (k.size() < 4 || k.size() <= bestPreLen || (k.back() != ' ' && k.back() != ':')) continue;
            if (en.compare(0, k.size(), k) == 0) { bestPre = &kv.second; bestPreLen = k.size(); }
        }
        if (bestPre) return *bestPre + en.substr(bestPreLen);
        for (size_t at = en.find(": "); at != std::string::npos; at = en.find(": ", at + 2)) {
            auto tail = g_tr.find(en.substr(at + 2));
            if (tail != g_tr.end()) return en.substr(0, at + 2) + tail->second;
        }
        return en;
    }
    for (const Pair& p : kExact)
        if (en == p.en) return p.ru;
    std::vector<std::string> caps, bestCaps;
    size_t lit = 0, bestLit = 0;
    const char* best = nullptr;
    for (const Pair& p : kTemplate)
        if (matchTemplate(p.en, en, &caps, &lit) && lit > bestLit) {
            best = p.ru; bestLit = lit; bestCaps = caps;
        }
    if (best) {
        for (std::string& c : bestCaps)
            for (const Pair& p : kExact)
                if (c == p.en) { c = p.ru; break; }
        return applyTemplate(best, bestCaps);
    }
    const Pair* bestPre = nullptr;
    size_t bestPreLen = 0;
    for (const Pair& p : kPrefix) {
        const size_t n = strlen(p.en);
        if (n > bestPreLen && en.compare(0, n, p.en) == 0) { bestPre = &p; bestPreLen = n; }
    }
    if (bestPre) return std::string(bestPre->ru) + en.substr(bestPreLen);
    for (size_t at = en.find(": "); at != std::string::npos; at = en.find(": ", at + 2)) {
        const std::string tail = en.substr(at + 2);
        for (const Pair& p : kExact)
            if (tail == p.en) return en.substr(0, at + 2) + p.ru;
    }
    return en;
}
}  // namespace

std::string trText(const std::string& en) {
    if (!g_lang) return en;
    if (g_lang >= 2) {
        auto it = g_tr.find(en);
        if (it != g_tr.end()) return it->second;
    }
    if (en.find('\n') == std::string::npos) return trLine(en);
    // a multi-line notice (startup): each line on its own
    std::string out;
    size_t a = 0;
    while (a <= en.size()) {
        const size_t b = en.find('\n', a);
        const std::string line = en.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (!out.empty() || a) out += '\n';
        out += line.empty() ? line : trLine(line);
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

}  // namespace ui
