// The text of the WoWVita converter window in English, German, French, Spanish, Russian and Brazilian Portuguese (window texts not yet translated: English shows) (portable; tests/vita_core_test.cpp checks it).
// The English text is the key: a text without a translation shows in English. "%1", "%2" ... are filled by fmt().
#pragma once
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace w3vita {

// One language choice drives both this window and the conversion: `code` (saved in w3dvita.ini), its own name,
// "Language" in it, and the game locale passed to w3dconv as --locale (DBC texts and the Data/<locale>/ archives).
struct LangInfo { const char* code; const char* label; const char* word; const char* locale; };
inline const std::vector<LangInfo>& languages() {
    static const std::vector<LangInfo> v = {{"en", "English", "Language", "enUS"}, {"de", "Deutsch", "Sprache", "deDE"},
                                            {"fr", "Français", "Langue", "frFR"}, {"es", "Español", "Idioma", "esES"},
                                            {"ru", "Русский", "Язык", "ruRU"},
                                            {"pt", "Português (BR)", "Idioma", "ptBR"}};
    return v;
}
// The game locale of language `lang` (index into languages()); English for an out-of-range index.
inline const char* gameLocale(int lang) {
    return lang >= 0 && (size_t)lang < languages().size() ? languages()[(size_t)lang].locale : "enUS";
}

struct TextRow { const char* en; const char* de; const char* fr; const char* es; const char* ru; };
inline const std::vector<TextRow>& textRows() {
    static const std::vector<TextRow> v = {
        {"WoWVita converter", "WoWVita-Konverter", "Convertisseur WoWVita", "Conversor de WoWVita", "Конвертер WoWVita"},
        {"Drop your WoW 1.12.1 \"Data\" folder on this window, then press a button.",
         "Ziehen Sie den „Data“-Ordner Ihres WoW 1.12.1 auf dieses Fenster und klicken Sie dann auf eine Schaltfläche.",
         "Déposez le dossier « Data » de votre WoW 1.12.1 sur cette fenêtre, puis cliquez sur un bouton.",
         "Arrastra la carpeta «Data» de tu WoW 1.12.1 a esta ventana y pulsa un botón.",
         "Перетащите папку «Data» вашего WoW 1.12.1 на это окно, затем нажмите кнопку."},
        {"WoW Data folder", "WoW-Data-Ordner", "Dossier Data de WoW", "Carpeta Data de WoW", "Папка Data игры WoW"},
        {"Drop your WoW 1.12.1 Data folder here (or on the program's icon).",
         "Ziehen Sie den Data-Ordner Ihres WoW 1.12.1 hierher (oder auf das Programmsymbol).",
         "Déposez ici le dossier Data de votre WoW 1.12.1 (ou sur l'icône du programme).",
         "Arrastra aquí la carpeta Data de tu WoW 1.12.1 (o sobre el icono del programa).",
         "Перетащите сюда папку Data вашего WoW 1.12.1 (или на значок программы)."},
        {"No terrain.MPQ there: choose the Data folder of a full WoW 1.12.1 client.",
         "Dort ist keine terrain.MPQ: Wählen Sie den Data-Ordner eines vollständigen WoW-1.12.1-Clients.",
         "Pas de terrain.MPQ ici : choisissez le dossier Data d'un client WoW 1.12.1 complet.",
         "No hay terrain.MPQ ahí: elige la carpeta Data de un cliente completo de WoW 1.12.1.",
         "Здесь нет terrain.MPQ: выберите папку Data полного клиента WoW 1.12.1."},
        {"Game data found.", "Spieldaten gefunden.", "Données du jeu trouvées.", "Datos del juego encontrados.", "Данные игры найдены."},
        {"Output folder (what you copy to the Vita)", "Ausgabeordner (das kopieren Sie auf die Vita)", "Dossier de sortie (ce que vous copiez sur la Vita)",
         "Carpeta de salida (lo que copias a la Vita)", "Папка вывода (её содержимое копируется на Vita)"},
        {"Browse...", "Durchsuchen...", "Parcourir...", "Examinar...", "Обзор..."},
        {"Open folder", "Ordner öffnen", "Ouvrir le dossier", "Abrir carpeta", "Открыть папку"},
        {"Cancel", "Abbrechen", "Annuler", "Cancelar", "Отмена"},
        // the buttons and their descriptions
        {"Quick test", "Schnelltest", "Test rapide", "Prueba rápida", "Быстрый тест"},
        {"Elwynn Forest and Northshire, interface and sound. Start with this one.",
         "Wald von Elwynn und Nordhain, Oberfläche und Ton. Beginnen Sie hiermit.",
         "Forêt d'Elwynn et Comté-du-Nord, interface et son. Commencez par celui-ci.",
         "Bosque de Elwynn y Villanorte, interfaz y sonido. Empieza por este.",
         "Элвиннский лес и Нортшир, интерфейс и звук. Начните с этого."},
        {"Whole game", "Ganzes Spiel", "Jeu complet", "Juego completo", "Вся игра"},
        {"Every map and dungeon, interface and sound (about 5 GB of disk space).",
         "Jede Karte und jeder Dungeon, Oberfläche und Ton (ca. 5 GB Speicherplatz).",
         "Toutes les cartes et tous les donjons, interface et son (environ 5 Go d'espace disque).",
         "Todos los mapas y mazmorras, interfaz y sonido (unos 5 GB de espacio en disco).",
         "Все карты и подземелья, интерфейс и звук (около 5 ГБ на диске)."},
        {"Update texts", "Texte aktualisieren", "Mettre à jour les textes", "Actualizar textos", "Обновить тексты"},
        {"Only the text files (spells, descriptions ...) again.", "Nur die Textdateien (Zauber, Beschreibungen ...) neu erzeugen.",
         "Régénère seulement les fichiers de texte (sorts, descriptions ...).", "Solo vuelve a generar los archivos de texto (hechizos, descripciones ...).",
         "Только текстовые файлы (заклинания, описания ...) заново."},
        {"Update grass and sky", "Gras und Himmel aktualisieren", "Mettre à jour herbe et ciel", "Actualizar hierba y cielo", "Обновить траву и небо"},
        {"Grass and animated skies, for a pack made before them.", "Gras und animierte Himmel, für ein Paket, das ohne sie erstellt wurde.",
         "Herbe et ciels animés, pour un pack créé avant eux.", "Hierba y cielos animados, para un paquete creado antes de ellos.",
         "Трава и анимированное небо — для пакета, созданного без них."},
        {"Update map pictures", "Kartenbilder aktualisieren", "Mettre à jour les images de carte", "Actualizar imágenes de mapa", "Обновить изображения карт"},
        {"Update creatures", "Kreaturen aktualisieren", "Mettre à jour les créatures", "Actualizar criaturas", "Обновить существ"},
        {"Small update for revision 23 data only: creature animation variations (commonu-creatures.w3dp).",
         "Kleines Update nur für Daten der Revision 23: Animationsvarianten der Kreaturen (commonu-creatures.w3dp).",
         "Petite mise à jour pour les données de révision 23 seulement : variantes d'animation des créatures (commonu-creatures.w3dp).",
         "Actualización pequeña solo para datos de revisión 23: variaciones de animación de criaturas (commonu-creatures.w3dp).",
         "Малое обновление только для данных ревизии 23: варианты анимации существ (commonu-creatures.w3dp)."},
        {"Update grass (Silverpine)", "Gras aktualisieren (Silberwald)", "Mettre à jour l'herbe (Forêt des Pins argentés)", "Actualizar hierba (Bosque de Argénteos)", "Обновить траву (Серебряный бор)"},
        {"Small update for revision 25 data only: Eastern Kingdoms grass (map0u-grass.w3dp + commonu-grass.w3dp, copy both).",
         "Kleines Update nur für Daten der Revision 25: Gras der Östlichen Königreiche (map0u-grass.w3dp + commonu-grass.w3dp, beide kopieren).",
         "Petite mise à jour pour les données de révision 25 seulement : herbe des Royaumes de l'Est (map0u-grass.w3dp + commonu-grass.w3dp, copier les deux).",
         "Actualización pequeña solo para datos de revisión 25: hierba de los Reinos del Este (map0u-grass.w3dp + commonu-grass.w3dp, copia ambos).",
         "Малое обновление только для данных ревизии 25: трава Восточных королевств (map0u-grass.w3dp + commonu-grass.w3dp, копируйте оба)."},
        {"Update grass (all zones)", "Gras aktualisieren (alle Gebiete)", "Mettre à jour l'herbe (toutes les zones)", "Actualizar hierba (todas las zonas)", "Обновить траву (все зоны)"},
        {"Small update for revision 26 data only: the right plants in every zone (map*u-plants.w3dp + commonu-plants.w3dp, copy all).",
         "Kleines Update nur für Daten der Revision 26: die richtigen Pflanzen in jedem Gebiet (map*u-plants.w3dp + commonu-plants.w3dp, alle kopieren).",
         "Petite mise à jour pour les données de révision 26 seulement : les bonnes plantes dans chaque zone (map*u-plants.w3dp + commonu-plants.w3dp, tout copier).",
         "Actualización pequeña solo para datos de revisión 26: las plantas correctas en cada zona (map*u-plants.w3dp + commonu-plants.w3dp, copia todos).",
         "Малое обновление только для данных ревизии 26: правильные растения в каждой зоне (map*u-plants.w3dp + commonu-plants.w3dp, копируйте все)."},
        {"Plants update (revision 26 to 27)", "Pflanzen-Update (Revision 26 zu 27)", "Mise à jour des plantes (révision 26 vers 27)", "Actualización de plantas (revisión 26 a 27)", "Обновление растений (ревизия 26 до 27)"},
        {"Update water", "Wasser aktualisieren", "Mettre à jour l'eau", "Actualizar agua", "Обновить воду"},
        {"Small update for revision 27 data only: the water's own colours over the day and its opacity (commonu-water.w3dp).",
         "Kleines Update nur für Daten der Revision 27: die eigenen Farben des Wassers im Tagesverlauf und seine Deckkraft (commonu-water.w3dp).",
         "Petite mise à jour pour les données de révision 27 seulement : les couleurs propres de l'eau au fil de la journée et son opacité (commonu-water.w3dp).",
         "Actualización pequeña solo para datos de revisión 27: los colores propios del agua a lo largo del día y su opacidad (commonu-water.w3dp).",
         "Малое обновление только для данных ревизии 27: собственные цвета воды в течение дня и её прозрачность (commonu-water.w3dp)."},
        {"Water update (revision 27 to 28)", "Wasser-Update (Revision 27 zu 28)", "Mise à jour de l'eau (révision 27 vers 28)", "Actualización de agua (revisión 27 a 28)", "Обновление воды (ревизия 27 до 28)"},
        {"Update spell effects", "Zaubereffekte aktualisieren", "Mettre à jour les effets de sorts", "Actualizar efectos de hechizos", "Обновить эффекты заклинаний"},
        {"Small update for revision 28 data only: the spell effects that were missing (commonu-spells.w3dp).",
         "Kleines Update nur für Daten der Revision 28: die fehlenden Zaubereffekte (commonu-spells.w3dp).",
         "Petite mise à jour pour les données de révision 28 seulement : les effets de sorts manquants (commonu-spells.w3dp).",
         "Actualización pequeña solo para datos de revisión 28: los efectos de hechizos que faltaban (commonu-spells.w3dp).",
         "Малое обновление только для данных ревизии 28: недостающие эффекты заклинаний (commonu-spells.w3dp)."},
        {"Spell effects update (revision 28 to 29)", "Zaubereffekte-Update (Revision 28 zu 29)", "Mise à jour des effets de sorts (révision 28 vers 29)", "Actualización de efectos de hechizos (revisión 28 a 29)", "Обновление эффектов заклинаний (ревизия 28 до 29)"},
        {"Creature update (revision 23 to 24)", "Kreaturen-Update (Revision 23 zu 24)", "Mise à jour des créatures (révision 23 vers 24)", "Actualización de criaturas (revisión 23 a 24)", "Обновление существ (ревизия 23 до 24)"},
        {"Grass update (revision 25 to 26)", "Gras-Update (Revision 25 zu 26)", "Mise à jour de l'herbe (révision 25 vers 26)", "Actualización de hierba (revisión 25 a 26)", "Обновление травы (ревизия 25 до 26)"},
        {"Only the world map pictures (ui_maps.w3dp).", "Nur die Weltkartenbilder (ui_maps.w3dp).", "Seulement les images de la carte du monde (ui_maps.w3dp).",
         "Solo las imágenes del mapa del mundo (ui_maps.w3dp).", "Только изображения карты мира (ui_maps.w3dp)."},
        {"Horizon meshes", "Horizont-Meshes", "Maillages d'horizon", "Mallas del horizonte", "Сетки горизонта"},
        {"After a whole-game conversion: far buildings as one light mesh (a few minutes). The slow city visibility lists are an option below.",
         "Nach dem ganzen Spiel: ferne Gebäude als ein leichtes Mesh (einige Minuten). Stadt-Sichtbarkeit (langsam): Option unten.",
         "Après le jeu complet : bâtiments lointains en un maillage léger (quelques minutes). Visibilité des villes (lent) : option ci-dessous.",
         "Tras el juego completo: edificios lejanos en una malla ligera (unos minutos). Visibilidad de ciudades (lento): opción abajo.",
         "После всей игры: дальние здания одной лёгкой сеткой (несколько минут). Видимость городов (медленно) — опция ниже."},
        {"Update language only", "Nur Sprache hinzufügen", "Ajouter une langue seulement", "Añadir solo un idioma", "Добавить только язык"},
        {"Add the picked language to an existing conversion (lang/<locale>/). Run again per language.",
         "Die gewählte Sprache zu einer vorhandenen Konvertierung hinzufügen (lang/<locale>/). Für jede Sprache erneut ausführen.",
         "Ajouter la langue choisie à une conversion existante (lang/<locale>/). À relancer pour chaque langue.",
         "Añade el idioma elegido a una conversión existente (lang/<locale>/). Repítelo para cada idioma.",
         "Добавить выбранный язык к существующей конвертации (lang/<locale>/). Повторите для каждого языка."},
        {"Also make the horizon meshes after \"Whole game\" (far buildings, a few minutes)",
         "Nach „Ganzes Spiel“ auch die Horizont-Meshes erstellen (ferne Gebäude, einige Minuten)",
         "Créer aussi les maillages d'horizon après « Jeu complet » (bâtiments lointains, quelques minutes)",
         "Crear también las mallas del horizonte tras «Juego completo» (edificios lejanos, unos minutos)",
         "Также создать сетки горизонта после «Вся игра» (дальние здания, несколько минут)"},
        {"Also make the city visibility lists (capitals; slow, up to an hour)",
         "Auch die Stadt-Sichtbarkeitslisten erstellen (Hauptstädte; langsam, bis zu einer Stunde)",
         "Créer aussi les listes de visibilité des villes (capitales ; lent, jusqu'à une heure)",
         "Crear también las listas de visibilidad de ciudades (capitales; lento, hasta una hora)",
         "Также создать списки видимости городов (столицы; медленно, до часа)"},
        // the run
        {"Step %1 of %2: %3", "Schritt %1 von %2: %3", "Étape %1 sur %2 : %3", "Paso %1 de %2: %3", "Шаг %1 из %2: %3"},
        {"Skipped: an earlier step failed.", "Übersprungen: ein früherer Schritt ist fehlgeschlagen.", "Ignoré : une étape précédente a échoué.",
         "Omitido: un paso anterior falló.", "Пропущено: предыдущий шаг завершился с ошибкой."},
        {"!!! %1 is missing: keep all the program files together.", "!!! %1 fehlt: Alle Programmdateien müssen zusammen im selben Ordner bleiben.",
         "!!! %1 est introuvable : gardez tous les fichiers du programme ensemble.", "!!! Falta %1: mantén todos los archivos del programa juntos.",
         "!!! %1 не найден: держите все файлы программы вместе."},
        {"!!! The step ended with code %1. The LAST lines of %2 in the output folder say what went wrong.",
         "!!! Der Schritt endete mit Code %1. Die LETZTEN Zeilen von %2 im Ausgabeordner zeigen, was schiefging.",
         "!!! L'étape s'est terminée avec le code %1. Les DERNIÈRES lignes de %2 dans le dossier de sortie indiquent ce qui a échoué.",
         "!!! El paso terminó con el código %1. Las ÚLTIMAS líneas de %2 en la carpeta de salida dicen qué falló.",
         "!!! Шаг завершился с кодом %1. ПОСЛЕДНИЕ строки файла %2 в папке вывода покажут, что пошло не так."},
        {"Step done.", "Schritt abgeschlossen.", "Étape terminée.", "Paso completado.", "Шаг выполнен."},
        {"Cancelled after %1.", "Nach %1 abgebrochen.", "Annulé après %1.", "Cancelado tras %1.", "Отменено через %1."},
        {"Cancelled.", "Abgebrochen.", "Annulé.", "Cancelado.", "Отменено."},
        {"Done in %1. Copy the output folder itself (classic, except log_*.txt inside it) into ux0:data/wowvita/ on the Vita.",
         "Fertig in %1. Kopieren Sie den Ausgabeordner selbst (classic, außer log_*.txt darin) nach ux0:data/wowvita/ auf der Vita.",
         "Terminé en %1. Copiez le dossier de sortie lui-même (classic, sauf log_*.txt dedans) dans ux0:data/wowvita/ sur la Vita.",
         "Hecho en %1. Copia la carpeta de salida misma (classic, salvo log_*.txt dentro) a ux0:data/wowvita/ en la Vita.",
         "Готово за %1. Скопируйте саму папку вывода (classic, кроме log_*.txt внутри) в ux0:data/wowvita/ на Vita."},
        {"Done in %1. Copy the contents of the output folder (except log_*.txt) into ux0:data/wowvita/classic/ on the Vita (older loose-file installs: into ux0:data/wowvita/ itself, and delete stale commonu*.w3dp/map*u*.w3dp overlays after a full reconvert).",
         "Fertig in %1. Kopieren Sie den Inhalt des Ausgabeordners (außer log_*.txt) nach ux0:data/wowvita/classic/ auf der Vita (ältere lose Installation: direkt nach ux0:data/wowvita/, und löschen Sie nach einer vollständigen Neukonvertierung alte commonu*.w3dp/map*u*.w3dp-Overlays).",
         "Terminé en %1. Copiez le contenu du dossier de sortie (sauf log_*.txt) dans ux0:data/wowvita/classic/ sur la Vita (anciennes installations en fichiers libres : dans ux0:data/wowvita/ lui-même, et supprimez les anciens overlays commonu*.w3dp/map*u*.w3dp après une reconversion complète).",
         "Hecho en %1. Copia el contenido de la carpeta de salida (salvo log_*.txt) a ux0:data/wowvita/classic/ en la Vita (instalaciones antiguas de archivos sueltos: en ux0:data/wowvita/ mismo, y borra los overlays commonu*.w3dp/map*u*.w3dp antiguos tras una reconversión completa).",
         "Готово за %1. Скопируйте содержимое папки вывода (кроме log_*.txt) в ux0:data/wowvita/classic/ на Vita (старые установки отдельными файлами: в саму ux0:data/wowvita/, и удалите старые оверлеи commonu*.w3dp/map*u*.w3dp после полной переконвертации)."},
        {"Done in %1. WARNING: the output folder is named wrath, but this converter made classic data. Rename it to classic, then copy it into ux0:data/wowvita/; do not copy it as the wrath folder.",
         "Fertig in %1. WARNUNG: Der Ausgabeordner heißt wrath, aber dieser Konverter hat Classic-Daten erstellt. Benennen Sie ihn in classic um und kopieren Sie ihn dann nach ux0:data/wowvita/; kopieren Sie ihn nicht als wrath-Ordner.",
         "Terminé en %1. ATTENTION : le dossier de sortie s'appelle wrath, mais ce convertisseur a créé des données classic. Renommez-le en classic, puis copiez-le dans ux0:data/wowvita/ ; ne le copiez pas comme dossier wrath.",
         "Hecho en %1. AVISO: la carpeta de salida se llama wrath, pero este conversor creó datos classic. Renómbrala a classic y cópiala a ux0:data/wowvita/; no la copies como carpeta wrath.",
         "Готово за %1. ВНИМАНИЕ: папка вывода называется wrath, но этот конвертер создал данные classic. Переименуйте её в classic и скопируйте в ux0:data/wowvita/; не копируйте её как папку wrath."},
        {"Done in %1. Partial update: merge the contents of the output folder (except log_*.txt) into your existing ux0:data/wowvita/classic/ folder (or beside your packs in ux0:data/wowvita/ itself for an older loose-file install; partial files anywhere else are ignored); do not replace that folder.",
         "Fertig in %1. Teilaktualisierung: Führen Sie den Inhalt des Ausgabeordners (außer log_*.txt) mit Ihrem vorhandenen Ordner ux0:data/wowvita/classic/ zusammen (oder bei älterer loser Installation neben Ihren Paketen in ux0:data/wowvita/ selbst; Teil-Dateien anderswo werden ignoriert); ersetzen Sie diesen Ordner nicht.",
         "Terminé en %1. Mise à jour partielle : fusionnez le contenu du dossier de sortie (sauf log_*.txt) dans votre dossier ux0:data/wowvita/classic/ existant (ou à côté de vos packs dans ux0:data/wowvita/ lui-même pour une ancienne installation en fichiers libres ; les fichiers partiels ailleurs sont ignorés) ; ne remplacez pas ce dossier.",
         "Hecho en %1. Actualización parcial: combina el contenido de la carpeta de salida (salvo log_*.txt) con tu carpeta ux0:data/wowvita/classic/ existente (o junto a tus paquetes en ux0:data/wowvita/ mismo en una instalación antigua de archivos sueltos; los archivos parciales en otro sitio se ignoran); no reemplaces esa carpeta.",
         "Готово за %1. Частичное обновление: объедините содержимое папки вывода (кроме log_*.txt) с вашей существующей папкой ux0:data/wowvita/classic/ (или рядом с пакетами в самой ux0:data/wowvita/ при старой установке отдельными файлами; частичные файлы в других местах игнорируются); не заменяйте эту папку."},
        {"Done in %1. Partial update in a folder named wrath, but this is classic data: merge its contents (except log_*.txt) into your existing ux0:data/wowvita/classic/ folder; do not copy it as wrath or replace the classic folder.",
         "Fertig in %1. Teilaktualisierung in einem Ordner namens wrath, aber dies sind Classic-Daten: Führen Sie seinen Inhalt (außer log_*.txt) mit Ihrem vorhandenen Ordner ux0:data/wowvita/classic/ zusammen; kopieren Sie ihn nicht als wrath und ersetzen Sie den classic-Ordner nicht.",
         "Terminé en %1. Mise à jour partielle dans un dossier nommé wrath, mais ce sont des données classic : fusionnez son contenu (sauf log_*.txt) dans votre dossier ux0:data/wowvita/classic/ existant ; ne le copiez pas comme wrath et ne remplacez pas le dossier classic.",
         "Hecho en %1. Actualización parcial en una carpeta llamada wrath, pero son datos classic: combina su contenido (salvo log_*.txt) con tu carpeta ux0:data/wowvita/classic/ existente; no la copies como wrath ni reemplaces la carpeta classic.",
         "Готово за %1. Частичное обновление в папке wrath, но это данные classic: объедините её содержимое (кроме log_*.txt) с вашей существующей папкой ux0:data/wowvita/classic/; не копируйте её как wrath и не заменяйте папку classic."},
        {"Done in %1. Language added under lang/ in the output folder: merge the lang folder (except log_*.txt) into your existing ux0:data/wowvita/classic/ folder (or beside your packs in ux0:data/wowvita/ itself for an older loose-file install), then pick the language in Settings > Interface and restart. Run this again with another language to add it beside this one; do not replace that folder.",
         "Fertig in %1. Sprache unter lang/ im Ausgabeordner hinzugefügt: Führen Sie den Ordner lang (außer log_*.txt) mit Ihrem vorhandenen Ordner ux0:data/wowvita/classic/ zusammen (oder bei älterer loser Installation neben Ihren Paketen in ux0:data/wowvita/ selbst), wählen Sie dann die Sprache unter Einstellungen > Oberfläche und starten Sie neu. Führen Sie dies mit einer anderen Sprache erneut aus, um sie daneben hinzuzufügen; ersetzen Sie diesen Ordner nicht.",
         "Terminé en %1. Langue ajoutée sous lang/ dans le dossier de sortie : fusionnez le dossier lang (sauf log_*.txt) dans votre dossier ux0:data/wowvita/classic/ existant (ou à côté de vos packs dans ux0:data/wowvita/ lui-même pour une ancienne installation en fichiers libres), puis choisissez la langue dans Paramètres > Interface et redémarrez. Relancez avec une autre langue pour l'ajouter à côté de celle-ci ; ne remplacez pas ce dossier.",
         "Hecho en %1. Idioma añadido bajo lang/ en la carpeta de salida: combina la carpeta lang (salvo log_*.txt) con tu carpeta ux0:data/wowvita/classic/ existente (o junto a tus paquetes en ux0:data/wowvita/ mismo en una instalación antigua de archivos sueltos), luego elige el idioma en Ajustes > Interfaz y reinicia. Repítelo con otro idioma para añadirlo junto a este; no reemplaces esa carpeta.",
         "Готово за %1. Язык добавлен в lang/ в папке вывода: объедините папку lang (кроме log_*.txt) с вашей существующей папкой ux0:data/wowvita/classic/ (или рядом с пакетами в самой ux0:data/wowvita/ при старой установке отдельными файлами), затем выберите язык в Настройки > Интерфейс и перезапустите. Повторите с другим языком, чтобы добавить его рядом; не заменяйте эту папку."},
        {"Done in %1. Language added under lang/ in a folder named wrath, but this is classic data: merge the lang folder into your existing ux0:data/wowvita/classic/ folder, then pick the language in Settings > Interface and restart; do not copy it as wrath or replace the classic folder.",
         "Fertig in %1. Sprache unter lang/ in einem Ordner namens wrath hinzugefügt, aber dies sind Classic-Daten: Führen Sie den Ordner lang mit Ihrem vorhandenen Ordner ux0:data/wowvita/classic/ zusammen, wählen Sie dann die Sprache unter Einstellungen > Oberfläche und starten Sie neu; kopieren Sie ihn nicht als wrath und ersetzen Sie den classic-Ordner nicht.",
         "Terminé en %1. Langue ajoutée sous lang/ dans un dossier nommé wrath, mais ce sont des données classic : fusionnez le dossier lang dans votre dossier ux0:data/wowvita/classic/ existant, puis choisissez la langue dans Paramètres > Interface et redémarrez ; ne le copiez pas comme wrath et ne remplacez pas le dossier classic.",
         "Hecho en %1. Idioma añadido bajo lang/ en una carpeta llamada wrath, pero son datos classic: combina la carpeta lang con tu carpeta ux0:data/wowvita/classic/ existente, luego elige el idioma en Ajustes > Interfaz y reinicia; no la copies como wrath ni reemplaces la carpeta classic.",
         "Готово за %1. Язык добавлен в lang/ в папке wrath, но это данные classic: объедините папку lang с вашей существующей папкой ux0:data/wowvita/classic/, затем выберите язык в Настройки > Интерфейс и перезапустите; не копируйте её как wrath и не заменяйте папку classic."},
        {"All done in %1.", "Alles fertig in %1.", "Tout est terminé en %1.", "Todo listo en %1.", "Всё готово за %1."},
        {"Finished with errors after %1: see the log_*.txt files in the output folder.",
         "Mit Fehlern beendet nach %1: siehe die log_*.txt-Dateien im Ausgabeordner.",
         "Terminé avec des erreurs après %1 : voir les fichiers log_*.txt dans le dossier de sortie.",
         "Terminado con errores tras %1: consulta los archivos log_*.txt de la carpeta de salida.",
         "Завершено с ошибками через %1: см. файлы log_*.txt в папке вывода."},
        {"Steps with errors: %1", "Schritte mit Fehlern: %1", "Étapes en erreur : %1", "Pasos con errores: %1", "Шагов с ошибками: %1"},
        {" - %1% (%2 of %3)", " - %1% (%2 von %3)", " - %1% (%2 sur %3)", " - %1% (%2 de %3)", " - %1% (%2 из %3)"},
        // messages and dialogs
        {"Choose an output folder.", "Wählen Sie einen Ausgabeordner.", "Choisissez un dossier de sortie.", "Elige una carpeta de salida.", "Выберите папку вывода."},
        {"Drop your WoW 1.12.1 Data folder (the one with terrain.MPQ) on this window first.",
         "Ziehen Sie zuerst den Data-Ordner Ihres WoW 1.12.1 (den mit terrain.MPQ) auf dieses Fenster.",
         "Déposez d'abord le dossier Data de votre WoW 1.12.1 (celui qui contient terrain.MPQ) sur cette fenêtre.",
         "Primero arrastra a esta ventana la carpeta Data de tu WoW 1.12.1 (la que contiene terrain.MPQ).",
         "Сначала перетащите на это окно папку Data вашего WoW 1.12.1 (ту, где лежит terrain.MPQ)."},
        {"No map0.w3dp in the output folder: run \"Whole game\" first.", "Keine map0.w3dp im Ausgabeordner: Führen Sie zuerst „Ganzes Spiel“ aus.",
         "Pas de map0.w3dp dans le dossier de sortie : lancez d'abord « Jeu complet ».", "No hay map0.w3dp en la carpeta de salida: ejecuta primero «Juego completo».",
         "В папке вывода нет map0.w3dp: сначала запустите «Вся игра»."},
        {"No conversion in the output folder yet: run \"Whole game\" first, then add a language to it.",
         "Noch keine Konvertierung im Ausgabeordner: Führen Sie zuerst „Ganzes Spiel“ aus und fügen Sie dann eine Sprache hinzu.",
         "Pas encore de conversion dans le dossier de sortie : lancez d'abord « Jeu complet », puis ajoutez-y une langue.",
         "Aún no hay ninguna conversión en la carpeta de salida: ejecuta primero «Juego completo» y luego añade un idioma.",
         "В папке вывода ещё нет конвертации: сначала запустите «Вся игра», затем добавьте к ней язык."},
        {"w3dconv.exe is not next to this program.", "w3dconv.exe liegt nicht neben diesem Programm.", "w3dconv.exe ne se trouve pas à côté de ce programme.",
         "w3dconv.exe no está junto a este programa.", "w3dconv.exe лежит не рядом с этой программой."},
        {"This converts the whole game: it takes a while and about 5 GB of disk space. Start?",
         "Das konvertiert das ganze Spiel: Es dauert eine Weile und braucht etwa 5 GB Speicherplatz. Starten?",
         "Ceci convertit tout le jeu : cela prend du temps et environ 5 Go d'espace disque. Démarrer ?",
         "Esto convierte todo el juego: tarda un rato y ocupa unos 5 GB de disco. ¿Empezar?",
         "Будет сконвертирована вся игра: это займёт время и около 5 ГБ на диске. Начать?"},
        {"Data folder of the WoW 1.12.1 client", "Data-Ordner des WoW-1.12.1-Clients", "Dossier Data du client WoW 1.12.1", "Carpeta Data del cliente de WoW 1.12.1",
         "Папка Data клиента WoW 1.12.1"},
        {"Output folder", "Ausgabeordner", "Dossier de sortie", "Carpeta de salida", "Папка вывода"},
        {"A conversion is running. Cancel it and exit?", "Eine Konvertierung läuft. Abbrechen und beenden?", "Une conversion est en cours. L'annuler et quitter ?",
         "Hay una conversión en curso. ¿Cancelarla y salir?", "Идёт конвертация. Отменить её и выйти?"},
        // the titles of the steps (the log shows them)
        {"Interface and texts", "Oberfläche und Texte", "Interface et textes", "Interfaz y textos", "Интерфейс и тексты"},
        {"Sound and music", "Ton und Musik", "Son et musique", "Sonido y música", "Звук и музыка"},
        {"Elwynn Forest and Northshire", "Wald von Elwynn und Nordhain", "Forêt d'Elwynn et Comté-du-Nord", "Bosque de Elwynn y Villanorte", "Элвиннский лес и Нортшир"},
        {"The whole game (interface, sound, every map and dungeon)", "Das ganze Spiel (Oberfläche, Ton, jede Karte und jeder Dungeon)",
         "Tout le jeu (interface, son, toutes les cartes et tous les donjons)", "Todo el juego (interfaz, sonido, todos los mapas y mazmorras)",
         "Вся игра (интерфейс, звук, все карты и подземелья)"},
        {"Text files", "Textdateien", "Fichiers de texte", "Archivos de texto", "Текстовые файлы"},
        {"Grass and animated skies", "Gras und animierte Himmel", "Herbe et ciels animés", "Hierba y cielos animados", "Трава и анимированное небо"},
        {"Map pictures", "Kartenbilder", "Images de carte", "Imágenes de mapa", "Изображения карт"},
        {"Update texts re-makes your text files in %1. It must match the language your game was converted in, or your texts change language. Start?",
         "Texte aktualisieren erstellt Ihre Textdateien neu in %1. Das muss die Sprache sein, in der Ihr Spiel konvertiert wurde, sonst wechseln Ihre Texte die Sprache. Starten?",
         "Mettre à jour les textes refait vos fichiers de texte en %1. Ce doit être la langue de votre conversion, sinon vos textes changent de langue. Commencer ?",
         "Actualizar textos rehace tus archivos de texto en %1. Debe ser el idioma en que convertiste el juego, o tus textos cambiarán de idioma. ¿Empezar?",
         "Обновление текстов пересоздаёт текстовые файлы на языке %1. Он должен совпадать с языком конвертации игры, иначе тексты сменят язык. Начать?"},
        // parts of titles that carry a pack name
        {"Horizon meshes of ", "Horizont-Meshes von ", "Maillages d'horizon de ", "Mallas del horizonte de ", "Сетки горизонта: "},
        {"Visibility (PVS) of the capitals in ", "Sichtbarkeit (PVS) der Hauptstädte in ", "Visibilité (PVS) des capitales dans ", "Visibilidad (PVS) de las capitales en ",
         "Видимость (PVS) столиц в "},
        {"(report: ", "(Bericht: ", "(rapport : ", "(informe: ", "(отчёт: "},
    };
    return v;
}

// The text in language `lang` (index into languages()); English, or the English text itself when there is no translation.
inline std::string tr(const std::string& en, int lang) {
    if (lang <= 0 || lang > 4) return en;
    static std::map<std::string, const TextRow*> idx;
    if (idx.empty()) for (const TextRow& r : textRows()) idx[r.en] = &r;
    auto it = idx.find(en);
    if (it == idx.end()) return en;
    const char* t = lang == 1 ? it->second->de : lang == 2 ? it->second->fr : lang == 3 ? it->second->es : it->second->ru;
    return t && *t ? t : en;
}

// "%1" .. "%9" replaced by the arguments.
inline std::string fmt(std::string s, const std::vector<std::string>& args) {
    for (size_t i = args.size(); i-- > 0;) {
        const std::string key = "%" + std::to_string(i + 1);
        for (size_t at = 0; (at = s.find(key, at)) != std::string::npos; at += args[i].size()) s.replace(at, key.size(), args[i]);
    }
    return s;
}

// A step title as the log shows it: the whole text, or the English parts of a title with a pack name translated.
inline std::string trTitle(const std::string& title, int lang) {
    if (lang <= 0) return title;
    const std::string whole = tr(title, lang);
    if (whole != title) return whole;
    std::string s = title;
    for (const char* part : {"Horizon meshes of ", "Visibility (PVS) of the capitals in ", "(report: "}) {
        const size_t at = s.find(part);
        if (at != std::string::npos) s.replace(at, std::strlen(part), tr(part, lang));
    }
    return s;
}

}  // namespace w3vita
