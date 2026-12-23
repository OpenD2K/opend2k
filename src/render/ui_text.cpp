#include "render/ui_text.hpp"
#include "formats/language.hpp"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace d2k::render {

namespace {

struct Row {
    const char* en;
    const char* fr;
    const char* de;
    const char* es;
    const char* ru;
};

// Kept short so they fit the buttons and slots.
constexpr Row kRows[] = {
    {"OPTIONS", "OPTIONS", "OPTIONEN", "OPCIONES", "МЕНЮ"},
    {"UPGRADE", "AMÉLIORER", "AUFRÜSTEN", "MEJORAR", "УЛУЧШИТЬ"},
    {"STARPORT", "ASTROPORT", "RAUMHAFEN", "ASTROPUERTO", "КОСМОПОРТ"},
    {"PURCHASE", "ACHETER", "KAUFEN", "COMPRAR", "КУПИТЬ"},
    {"CANCEL", "ANNULER", "ABBRUCH", "CANCELAR", "ОТМЕНА"},
    {"NOTHING TO BUILD", "RIEN À CONSTRUIRE", "NICHTS ZU BAUEN", "NADA QUE CONSTRUIR", "НЕЧЕГО СТРОИТЬ"},
    {"READY", "PRÊT", "BEREIT", "LISTO", "ГОТОВО"},
    {"HOLD", "PAUSE", "HALT", "PAUSA", "ПАУЗА"},
    {"RADAR OFFLINE", "RADAR INACTIF", "RADAR AUS", "RADAR INACTIVO", "РАДАР ОТКЛЮЧЁН"},
    {"UPGRADES", "AMÉLIORATIONS", "AUFRÜSTUNG", "MEJORAS", "УЛУЧШЕНИЯ"},
    {"PALACE", "PALAIS", "PALAST", "PALACIO", "ДВОРЕЦ"},
    {"LEFT", "RESTE", "ÜBRIG", "QUEDAN", "ОСТ."},
    {"ORDER", "COMMANDE", "AUFTRAG", "PEDIDO", "ЗАКАЗ"},
    {"FRIGATE ON ITS WAY", "FRÉGATE EN ROUTE", "FREGATTE UNTERWEGS", "FRAGATA EN CAMINO", "ФРЕГАТ В ПУТИ"},
    {"Buildings", "Bâtiments", "Gebäude", "Edificios", "Здания"},
    {"Infantry", "Infanterie", "Infanterie", "Infantería", "Пехота"},
    {"Vehicles", "Véhicules", "Fahrzeuge", "Vehículos", "Техника"},
    {"Special", "Spécial", "Spezial", "Especial", "Особое"},
    {"Repair", "Réparer", "Reparieren", "Reparar", "Ремонт"},
    {"Sell", "Vendre", "Verkaufen", "Vender", "Продать"},
    {"Guard", "Garde", "Wache", "Guardia", "Охрана"},
    {"Retreat", "Retraite", "Rückzug", "Retirada", "Отступление"},
    {"Upgrades", "Améliorations", "Aufrüstung", "Mejoras", "Улучшения"},
    {"Starport", "Astroport", "Raumhafen", "Astropuerto", "Космопорт"},
    {"Options", "Options", "Optionen", "Opciones", "Настройки"},
    {"Credits", "Crédits", "Credits", "Créditos", "Солярисы"},
    {"Power", "Énergie", "Energie", "Energía", "Энергия"},
    {"Mission timer", "Minuteur", "Missionszeit", "Tiempo de misión", "Таймер миссии"},
    {"Output", "Production", "Leistung", "Producción", "Выработка"},
    {"Demand", "Demande", "Bedarf", "Demanda", "Расход"},
    {"Cash", "Argent", "Bargeld", "Dinero", "Деньги"},
    {"Spice", "Épice", "Spice", "Especia", "Пряность"},
    {"Then click a building (or a damaged vehicle)", "Puis cliquez un bâtiment (ou un véhicule)",
     "Dann ein Gebäude (oder Fahrzeug) klicken", "Luego clic en un edificio (o vehículo)", "Затем щёлкните здание (или технику)"},
    {"Then click one of your buildings", "Puis cliquez un de vos bâtiments", "Dann eines Ihrer Gebäude klicken",
     "Luego clic en un edificio tuyo", "Затем щёлкните своё здание"},
    {"Selected units hold and guard their area", "Les unités gardent leur zone", "Einheiten bewachen ihr Gebiet",
     "Las unidades guardan su zona", "Отряд охраняет свой район"},
    {"Selected units fall back to the base", "Les unités rentrent à la base", "Einheiten ziehen sich zur Basis zurück",
     "Las unidades vuelven a la base", "Отряд отходит на базу"},
    {"Shows the building upgrades", "Affiche les améliorations", "Zeigt die Aufrüstungen", "Muestra las mejoras",
     "Показать улучшения"},
    {"Nothing can be upgraded now", "Rien à améliorer", "Nichts aufzurüsten", "Nada que mejorar", "Нечего улучшать"},
    {"Order units at today's prices (CHOAM)", "Commander au prix du jour (CHOAM)", "Einheiten zum Tagespreis (CHOAM)",
     "Unidades al precio de hoy (CHOAM)", "Заказ по текущим ценам (CHOAM)"},
    {"Needs a Starport", "Nécessite un astroport", "Benötigt einen Raumhafen", "Requiere un astropuerto", "Нужен космопорт"},
    {"Pause menu (Esc)", "Menu pause (Échap)", "Pausenmenü (Esc)", "Menú de pausa (Esc)", "Меню паузы (Esc)"},
    {"Below 100%: slower building, no radar", "Sous 100 % : construction lente, pas de radar", "Unter 100 %: langsamer Bau, kein Radar",
     "Bajo 100 %: obras lentas, sin radar", "Ниже 100%: медленная стройка, нет радара"},
    {"Refineries and silos store the spice", "Raffineries et silos stockent l'épice", "Raffinerien und Silos lagern Spice",
     "Refinerías y silos guardan la especia", "Пряность хранится на заводах и в хранилищах"},
    {"Click to show this tab", "Cliquez pour afficher", "Klicken zum Anzeigen", "Clic para mostrar", "Щёлкните, чтобы открыть"},
    {"Nothing to build here yet", "Rien à construire ici", "Hier noch nichts zu bauen", "Aún nada que construir", "Пока нечего строить"},
    {"Scroll", "Défiler", "Blättern", "Desplazar", "Прокрутка"},
    {"Right click: a page", "Clic droit : une page", "Rechtsklick: eine Seite", "Clic derecho: una página", "ПКМ: страница"},
    {"Left: build", "Gauche : construire", "Links: bauen", "Izq.: construir", "ЛКМ: строить"},
    {"Left: build   Right: hold / cancel", "Gauche : construire   Droit : pause / annuler", "Links: bauen   Rechts: Halt / Abbruch",
     "Izq.: construir   Der.: pausa / cancelar", "ЛКМ: строить   ПКМ: пауза / отмена"},
    {"Ready - left click, then place it", "Prêt - cliquez puis placez-le", "Bereit - klicken, dann platzieren",
     "Listo - clic y colócalo", "Готово - щёлкните и разместите"},
    {"Left: pick   Right: unpick", "Gauche : choisir   Droit : retirer", "Links: wählen   Rechts: abwählen",
     "Izq.: elegir   Der.: quitar", "ЛКМ: выбрать   ПКМ: убрать"},
    {"Pay and send the frigate with the picks", "Payer et envoyer la frégate", "Bezahlen und Fregatte senden",
     "Pagar y enviar la fragata", "Оплатить и вызвать фрегат"},
    {"Drop all picks", "Tout retirer", "Alle abwählen", "Quitar todo", "Сбросить выбор"},
    {"Building upgrades", "Améliorations", "Gebäude-Aufrüstung", "Mejoras de edificios", "Улучшения зданий"},
    {"Upgrades unlock new units and structures", "Débloquent unités et bâtiments", "Schalten Einheiten und Gebäude frei",
     "Desbloquean unidades y edificios", "Открывают новые войска и здания"},
    {"Special weapons, launched when charged", "Armes spéciales, tirées une fois prêtes", "Spezialwaffen, bereit nach Aufladung",
     "Armas especiales, listas al cargar", "Спецоружие, пуск после зарядки"},
    {"Purchase", "Acheter", "Kaufen", "Comprar", "Купить"},
    {"Cancel", "Annuler", "Abbruch", "Cancelar", "Отмена"},
    {"Left: upgrade", "Gauche : améliorer", "Links: aufrüsten", "Izq.: mejorar", "ЛКМ: улучшить"},
    {"Another upgrade is running", "Une autre amélioration en cours", "Andere Aufrüstung läuft", "Otra mejora en curso", "Идёт другое улучшение"},
    {"On hold", "En pause", "Angehalten", "En pausa", "На паузе"},
    {"Left: resume   Right: cancel", "Gauche : reprendre   Droit : annuler", "Links: weiter   Rechts: Abbruch",
     "Izq.: seguir   Der.: cancelar", "ЛКМ: продолжить   ПКМ: отмена"},
    {"Right: hold", "Droit : pause", "Rechts: Halt", "Der.: pausa", "ПКМ: пауза"},
    {"On hold - left: resume, right: cancel", "En pause - gauche : reprendre, droit : annuler", "Halt - links: weiter, rechts: Abbruch",
     "En pausa - izq.: seguir, der.: cancelar", "Пауза - ЛКМ: продолжить, ПКМ: отмена"},
    {"Ready - left click to launch", "Prêt - cliquez pour lancer", "Bereit - klicken zum Start", "Listo - clic para lanzar", "Готово - щёлкните для пуска"},
    {"Charging (palace / airstrike)", "En charge (palais / frappe)", "Lädt (Palast / Luftschlag)", "Cargando (palacio / ataque)",
     "Зарядка (дворец / авиаудар)"},
    // The Sardaukar drop (not original; docs/play-as.md "Sardaukar drop").
    {"Sardaukar drop", "Largage de Sardaukars", "Sardaukar-Abwurf", "Lanzamiento de Sardaukar", "Высадка сардаукаров"},
    {"A carryall drops %d Sardaukar on the target", "Un transporteur largue %d Sardaukars sur la cible", "Ein Träger setzt %d Sardaukar am Ziel ab",
     "Un transportador lanza %d Sardaukar sobre el objetivo", "Транспортник высадит %d сардаукаров у цели"},
    {"Imperial tribute: +%d credits a minute", "Tribut impérial : +%d crédits par minute", "Kaiserlicher Tribut: +%d Credits pro Minute",
     "Tributo imperial: +%d créditos por minuto", "Имперская дань: +%d кредитов в минуту"},
    {"Guild favour: %d%% off, frigate %d%% sooner", "Faveur de la Guilde : -%d %%, frégate %d %% plus tôt",
     "Gunst der Gilde: %d %% billiger, Fregatte %d %% früher", "Favor de la Cofradía: %d %% menos, fragata %d %% antes",
     "Милость Гильдии: скидка %d%%, фрегат на %d%% раньше"},
    {"Click to resume", "Cliquer pour reprendre", "Klicken zum Fortsetzen",
     "Clic para reanudar", "Нажмите, чтобы продолжить"},
    {"Building %d%%", "Construction %d %%", "Bau %d %%",
     "Construyendo %d %%", "Строится %d%%"},
    {"%d waiting. Right-click clears these", "En attente (%d). Clic droit pour les retirer", "Wartend (%d). Rechtsklick entfernt alle",
     "En espera (%d). Clic derecho quita todos", "В очереди (%d). ПКМ убирает все копии"},
    {"Or use Ctrl+Shift+click", "Ou Ctrl+Maj+clic", "Oder Strg+Umschalt+Klick",
     "O usa Ctrl+Mayús+clic", "Или Ctrl+Shift+ЛКМ"},
    {"Credits reserved. Purchase or cancel for a refund.", "Crédits réservés. Achetez ou annulez pour être remboursé.", "Credits reserviert. Kaufen oder zur Erstattung abbrechen.",
     "Créditos reservados. Compra o cancela para recuperarlos.", "Солярисы зарезервированы. Купите или отмените для возврата."},
    {"%d waiting. Right-click removes one", "En attente (%d). Clic droit pour en retirer un", "Wartend (%d). Rechtsklick entfernt einen Auftrag",
     "En espera (%d). Clic derecho quita uno", "В очереди (%d). ПКМ убирает один заказ"},
    {"Columns", "Colonnes", "Spalten",
     "Columnas", "Столбцы"},
    {"Jump to this section", "Aller à cette section", "Zu diesem Abschnitt springen",
     "Ir a esta sección", "Перейти к разделу"},
    {"Click +1    Shift+click +10", "Clic +1    Maj+clic +10", "Klick +1    Umschalt+Klick +10",
     "Clic +1    Mayús+clic +10", "ЛКМ +1    Shift+ЛКМ +10"},
    {"%s+click adds to the infinite cycle", "%s+clic ajoute à la boucle infinie", "%s+Klick fügt zur Endlosschleife hinzu", "%s+clic añade al ciclo infinito", "%s+ЛКМ добавляет в бесконечный цикл"},
    {"Cmd+right-click removes one", "Cmd+clic droit en retire un", "Cmd+Rechtsklick entfernt einen Auftrag", "Cmd+clic derecho quita uno", "Cmd+ПКМ убирает один заказ"},
    {"Right-click cancels this type", "Clic droit annule tout ce type", "Rechtsklick storniert diesen Typ",
     "Clic derecho cancela este tipo", "ПКМ отменяет все заказы этого типа"},
    {"Ctrl+right-click removes one", "Ctrl+clic droit en retire un", "Strg+Rechtsklick entfernt eine Einheit",
     "Ctrl+clic derecho quita uno", "Ctrl+ПКМ убирает один заказ"},
// Per-area tables (one file each, so they can be edited independently).
#include "render/ui_text_radar.inc"
#include "render/ui_text_promises.inc"
#include "render/ui_text_common.inc"
#include "render/ui_text_menu.inc"
#include "render/ui_text_options.inc"
#include "render/ui_text_game.inc"
#include "render/ui_text_cheats.inc"
#include "render/ui_text_artpack.inc"
#include "render/ui_text_welcome.inc"
#include "render/ui_text_multiplayer.inc"
#include "render/ui_text_keys.inc"
#include "render/ui_text_wifi.inc"
#include "render/ui_text_messages.inc"
#include "render/ui_text_launcher.inc"
#include "render/ui_text_editor_core.inc"
#include "render/ui_text_editor.inc"
};

// Ukrainian: {English, Ukrainian}, a table of its own (generated from the rows above; same keys).
struct UkRow {
    const char* en;
    const char* uk;
};
constexpr UkRow kUkRows[] = {
#include "render/ui_text_uk.inc"
};

// Dutch: {English, Dutch} rows (ui_text_nl.inc), labels and option descriptions keyed by the English text as for
// Ukrainian; the terms follow assets/lang/nl/glossary.tsv.
constexpr UkRow kNlRows[] = {
#include "render/ui_text_nl.inc"
};

// Simplified Chinese: {English, Chinese} rows (ui_text_zh_cn.inc) and the option descriptions keyed by the option's
// English label (ui_text_option_help_zh_cn.inc); the terms follow assets/lang/zh-CN/glossary.tsv.
constexpr int kUkrainian = 5;
constexpr int kChinese = 6;
constexpr int kDutch = 7;
constexpr int kKorean = 8;
int lang = 0;  // 0 en, 1 fr, 2 de, 3 es, 4 ru, 5 uk, 6 zh-CN, 7 nl, 8 ko-KR

using TranslationTable = std::unordered_map<std::string_view, const char*>;
const TranslationTable& koreanText() {
    static const TranslationTable text = {
#include "render/ui_text_ko_kr.inc"
    };
    return text;
}

const TranslationTable& chineseText() {
    static const TranslationTable text = {
#include "render/ui_text_zh_cn.inc"
    };
    return text;
}

const TranslationTable& chineseHelp() {
    static const TranslationTable help = {
#include "render/ui_text_option_help_zh_cn.inc"
    };
    return help;
}

// Hover descriptions of the option rows (ui_text_option_help.inc).
struct HelpRow {
    const char* label;
    const char* clip;
    const char* en;
    const char* fr;
    const char* de;
    const char* es;
    const char* ru;
};
constexpr HelpRow kHelp[] = {
#include "render/ui_text_option_help.inc"
};

const std::unordered_map<std::string_view, const Row*>& table() {
    static const std::unordered_map<std::string_view, const Row*> t = [] {
        std::unordered_map<std::string_view, const Row*> m;
        for (const Row& r : kRows) m.emplace(r.en, &r);
        return m;
    }();
    return t;
}

const std::unordered_map<std::string_view, const char*>& ukTable() {
    static const std::unordered_map<std::string_view, const char*> t = [] {
        std::unordered_map<std::string_view, const char*> m;
        for (const UkRow& r : kUkRows) m.emplace(r.en, r.uk);
        return m;
    }();
    return t;
}

const std::unordered_map<std::string_view, const char*>& nlTable() {
    static const std::unordered_map<std::string_view, const char*> t = [] {
        std::unordered_map<std::string_view, const char*> m;
        for (const UkRow& r : kNlRows) m.emplace(r.en, r.uk);
        return m;
    }();
    return t;
}

}  // namespace

void setUiLanguage(const std::string& code) {
    lang = code == "fr" ? 1 : code == "de" ? 2 : code == "es" ? 3 : code.rfind("ru", 0) == 0 ? 4 : code == "uk" || code == "ua" ? kUkrainian : code == "nl" ? kDutch : 0;
    if (lang == 0 && (code.size() == 5 || (code.size() == 2 && (code[0] == 'k' || code[0] == 'K')))) {
        const auto id = formats::lang::fromCode(code);
        if (id == formats::lang::Id::Korean) lang = kKorean;
        if (id == formats::lang::Id::ChineseSimplified) lang = kChinese;
    }
}

int uiLanguage() { return lang; }

UiLanguageScope::UiLanguageScope() : saved_(lang) {}
UiLanguageScope::~UiLanguageScope() { lang = saved_; }

const char* skirmishCreditsOverride(const formats::lang::Resolved& language) {
    // OpenD2K's Text.UIB overlays use "Credits" for the authors. Our UI table uses it for money.
    return language.ownTextTsv.empty() ? nullptr : tr("Credits");
}

std::string trf(const char* englishFormat, ...) {
    const char* f = tr(englishFormat);
    char buf[1024];
    va_list ap;
    va_start(ap, englishFormat);
    const int size = std::vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    if (size < 0) return {};
    if (static_cast<std::size_t>(size) < sizeof buf) return std::string(buf, static_cast<std::size_t>(size));

    std::string result(static_cast<std::size_t>(size) + 1, '\0');
    va_start(ap, englishFormat);
    std::vsnprintf(result.data(), result.size(), f, ap);
    va_end(ap);
    result.resize(static_cast<std::size_t>(size));
    return result;
}

namespace {
// A label with a number in brackets ("Game speed (60 ticks/s)") without it.
std::string stripNumberBracket(const std::string& s) {
    const auto p = s.rfind(" (");
    if (p != std::string::npos && p + 2 < s.size() && s[p + 2] >= '0' && s[p + 2] <= '9') return s.substr(0, p);
    return s;
}
}  // namespace

const OptionHelp* optionHelp(const std::string& label) {
    // Keyed by the label in the current language (and the English one): rebuilt when the language changes.
    static std::unordered_map<std::string, OptionHelp> map;
    static int builtFor = -1;
    if (builtFor != lang) {
        map.clear();
        builtFor = lang;
        for (const HelpRow& h : kHelp) {
            // Ukrainian, Dutch and Korean use the English help text as key; Chinese uses the label.
            const char* text = lang == 1 ? h.fr : lang == 2 ? h.de : lang == 3 ? h.es : lang == 4 ? h.ru
                               : lang == kUkrainian || lang == kDutch || lang == kKorean ? tr(h.en) : h.en;
            if (lang == kChinese) {
                if (auto it = chineseHelp().find(h.label); it != chineseHelp().end()) text = it->second;
            }
            if (!text || !*text) text = h.en;
            const OptionHelp v{text, h.clip};
            // "Game speed (%d ticks/s)": matched without the bracket, in English and in the current language.
            auto key = [](std::string k) {
                if (k.find('%') != std::string::npos && k.rfind(" (") != std::string::npos) k.resize(k.rfind(" ("));
                return k;
            };
            map.emplace(key(h.label), v);
            map.emplace(key(tr(h.label)), v);
        }
    }
    auto it = map.find(label);
    if (it == map.end()) it = map.find(stripNumberBracket(label));
    return it == map.end() ? nullptr : &it->second;
}

std::vector<std::string> coverageGaps(const std::string& code) {
    std::vector<std::string> gaps;
    std::unordered_map<std::string_view, bool> keys, labels;
    for (const Row& r : kRows) keys.emplace(r.en, true);
    for (const HelpRow& h : kHelp) {
        if (h.en && *h.en) keys.emplace(h.en, true);
        labels.emplace(h.label, true);
    }
    if (code == "zh-CN") {
        // Every English label has a row; every option description has one by its label.
        for (const Row& r : kRows)
            if (!chineseText().count(r.en)) gaps.emplace_back(r.en);
        for (const HelpRow& h : kHelp)
            if (h.en && *h.en && !chineseHelp().count(h.label)) gaps.push_back(std::string("help: ") + h.label);
        for (const auto& [en, zh] : chineseText()) {
            if (!keys.count(en)) gaps.push_back(std::string("stale: ") + std::string(en));
            if (!zh || !*zh) gaps.push_back(std::string("empty: ") + std::string(en));
        }
        for (const auto& [label, zh] : chineseHelp())
            if (!labels.count(label)) gaps.push_back(std::string("stale help: ") + std::string(label));
        return gaps;
    }
    // Ukrainian, Dutch and Korean: both labels and descriptions are keyed by the English text.
    const bool dutch = code == "nl";
    const auto& table = code == "ko-KR" ? koreanText() : dutch ? nlTable() : ukTable();
    for (const Row& r : kRows)
        if (!table.count(r.en)) gaps.emplace_back(r.en);
    for (const HelpRow& h : kHelp)
        if (h.en && *h.en && !table.count(h.en)) gaps.emplace_back(h.en);
    auto check = [&](const UkRow& u) {
        if (!keys.count(u.en)) gaps.push_back(std::string("stale: ") + u.en);
        if (!u.uk || !*u.uk) gaps.push_back(std::string("empty: ") + u.en);
    };
    if (code == "ko-KR") {
        for (const auto& [en, ko] : table) check({en.data(), ko});
    } else if (dutch) {
        for (const UkRow& u : kNlRows) check(u);
    } else {
        for (const UkRow& u : kUkRows)
            if (!keys.count(u.en)) gaps.push_back(std::string("stale: ") + u.en);
    }
    return gaps;
}

std::vector<std::string> ukrainianCoverageGaps() { return coverageGaps("uk"); }

const char* tr(const char* english) {
    if (lang == 0 || !english) return english;
    if (lang == kUkrainian) {
        const auto it = ukTable().find(english);
        return it != ukTable().end() && *it->second ? it->second : english;
    }
    if (lang == kDutch || lang == kKorean) {
        const auto& translations = lang == kDutch ? nlTable() : koreanText();
        const auto it = translations.find(english);
        return it != translations.end() && *it->second ? it->second : english;
    }
    if (lang == kChinese) {
        const auto it = chineseText().find(english);
        return it != chineseText().end() && *it->second ? it->second : english;
    }
    const auto& t = table();
    const auto it = t.find(english);
    if (it == t.end()) return english;
    const Row& r = *it->second;
    const char* s = lang == 1 ? r.fr : lang == 2 ? r.de : lang == 3 ? r.es : r.ru;
    return s && *s ? s : english;
}

}  // namespace d2k::render
