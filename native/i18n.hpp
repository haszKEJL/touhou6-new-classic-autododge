#pragma once
#include <array>
namespace i18n {
enum class Language { English, Polish, Russian };
inline Language valid(int value) { return value>=0 && value<3 ? Language(value):Language::English; }
struct Text {
    const char *hide, *language, *author, *version;
    std::array<const char*,4> names, descriptions;
    const char *armed, *enabled, *on, *off, *toggle, *hold, *unbound, *capture;
    const char *captureHelp, *holdHelp, *stopAll, *pausedHelp, *stats;
    const char *starting, *ready, *stopped, *error, *saveError;
    const char *prediction, *predictionHelp, *plannedRoute, *projectedMove;
    const char *enemyHitboxes, *spellHitboxes, *hitboxHelp;
    const char *playerHitbox, *pocLine, *showHud;
    const char *profileLabel, *profileCustom, *profileOneCC, *profileRecord, *profileTraining;
    const char *lastHitLabel, *blackBoxHelp;
    const char *scoreMode, *scoreModeHelp;
    const char *rage, *rageHelp;
    const char *oneCC, *oneCCHelp;
    const char *humanizer, *humanizerHelp;
};
inline constexpr std::array<Text,3> translations{{
    {"Hide [Ins]", "Language", "Author", "Version",
     {"Auto dodge", "Item collection", "Autobomb", "Autoplay"},
     {"Steers away from incoming threats.", "Collects power, bombs and extra lives.", "Uses a bomb when escape is blocked.", "Dodges, clears waves and builds power."},
     "Armed", "Enabled", "ON", "OFF", "Toggle", "Hold", "Unbound", "Press a key...",
     "Press a key. Esc: cancel. Backspace: clear binding.",
     "Hold: arm the feature, then hold its key. Settings are saved automatically.",
     "Disable all [F9]", "Insert closes the menu. The game keeps running while you edit.",
     "Power %d/128  |  Bombs %d  |  Bullets %d  |  Lasers %d",
     "Starting...", "Ready", "Engine stopped. Restart the game.", "Error", "Could not save settings.",
     "Show planned movement", "Cyan: predicted path. Ring: goal. Red: no safe route.", "Planned route", "Direction forecast",
     "Enemy hitboxes", "Spell hitboxes", "Green targets, red contact, pink bullets and lasers, yellow warnings.",
     "Player hitbox", "Collection line (POC)", "Mini status bar",
     "Profile", "Custom", "1CC", "Record", "Training",
     "Last hit", "Auto-saves 5s before death to death_*.txt in TouhouAssist.",
     "Score priority", "Collects blue items high and looks for safe graze. Detects Lunatic automatically.",
     "RAGE", "Needs Score priority. Favors early power, blue items and fast boss damage.",
     "1CC", "Autoplay only: zero bombs (blocks F6), wide margins and anti-trap survival.",
     "Humanizer", "Steadier movement, fewer abrupt turns and focus changes."},
    {"Ukryj [Ins]", "Język", "Autor", "Wersja",
     {"Automatyczny unik", "Zbieranie przedmiotów", "Autobomba", "Autoplay"},
     {"Koryguje ruch przy zagrożeniu.", "Zbiera moc, bomby i dodatkowe życia.", "Używa bomby, gdy nie ma ucieczki.", "Unika, strzela i zbiera moc do 128."},
     "Uzbrojony", "Włączony", "WŁ.", "WYŁ.", "Przełącz", "Przytrzymaj", "Brak", "Wciśnij klawisz",
     "Naciśnij klawisz. Esc: anuluj. Backspace: usuń przypisanie.",
     "Przytrzymaj: uzbrój funkcję i trzymaj jej klawisz. Ustawienia zapisują się same.",
     "Wyłącz wszystko [F9]", "Insert zamyka menu. Automatyka czeka, gra nadal trwa.",
     "Moc %d/128  |  Bomby %d  |  Pociski %d  |  Lasery %d",
     "Uruchamianie...", "Gotowy", "Silnik zatrzymany. Uruchom grę ponownie.", "Błąd", "Nie można zapisać ustawień.",
     "Pokaż planowany ruch", "Turkus: trasa. Okrąg: cel. Czerwony: brak bezpiecznej trasy.", "Planowana trasa", "Prognoza kierunku",
     "Hitboxy wrogów", "Hitboxy zaklęć", "Zielone cele, czerwony kontakt, różowe pociski i lasery, żółte ostrzeżenia.",
     "Hitbox gracza", "Linia zbierania (POC)", "Mini pasek stanu",
     "Profil", "Własny", "1CC", "Rekord", "Trening",
     "Ostatni hit", "Zapisuje 5 s przed śmiercią do death_*.txt w TouhouAssist.",
     "Priorytet wyniku", "Zbiera niebieskie wysoko i szuka okazji do graze. Sam wykrywa Lunatic.",
     "RAGE", "Wymaga priorytetu wyniku. Szybciej zbiera moc i ustawia się do strzału pod bossem.",
     "1CC", "Tylko Autoplay: zero bomb (blokuje F6), większy margines i ochrona przed pułapką.",
     "Humanizer", "Płynniejszy ruch, mniej nagłych zwrotów i zmian tempa."},
    {"Скрыть [Ins]", "Язык", "Автор", "Версия",
     {"Автоуклонение", "Сбор предметов", "Автобомба", "Автоигра"},
     {"Уклоняется от приближающихся угроз.", "Собирает силу, бомбы и жизни.", "Использует бомбу, если выхода нет.", "Уклоняется, бьёт врагов и копит силу."},
     "Готов", "Включено", "ВКЛ.", "ВЫКЛ.", "Переключать", "Удерживать", "Нет", "Клавиша...",
     "Нажмите клавишу. Esc: отмена. Backspace: удалить привязку.",
     "Удерживать: включите функцию и держите клавишу. Настройки сохраняются.",
     "Выключить всё [F9]", "Insert закрывает меню. Автоматика на паузе, игра продолжается.",
     "Сила %d/128  |  Бомбы %d  |  Пули %d  |  Лазеры %d",
     "Запуск...", "Готово", "Движок остановлен. Перезапустите игру.", "Ошибка", "Не удалось сохранить настройки.",
     "Показывать план движения", "Бирюзовый: путь. Круг: цель. Красный: нет безопасного пути.", "Планируемый путь", "Прогноз направления",
     "Хитбоксы врагов", "Хитбоксы заклинаний", "Зелёные цели, красный контакт, розовые пули и лазеры, жёлтые предупреждения.",
     "Хитбокс игрока", "Линия сбора (POC)", "Мини-панель статуса",
     "Профиль", "Свой", "1CC", "Рекорд", "Тренинг",
     "Последний хит", "Сохраняет 5 с до смерти в death_*.txt в TouhouAssist.",
     "Приоритет счёта", "Собирает синие предметы выше и ищет безопасный грейз. Сам определяет Lunatic.",
     "RAGE", "Нужен приоритет счёта. Быстро копит силу и старается бить босса снизу.",
     "1CC", "Только Автоигра: без бомб (блокирует F6), шире запас и защита от ловушек.",
     "Плавный ход", "Меньше резких поворотов и переключений скорости."}
}};
inline const Text& get(Language language) { return translations[size_t(valid(int(language)))]; }
struct Panel {
    std::array<const char*,3> tabs;
    std::array<const char*,6> pages;
    std::array<const char*,6> stats;
    std::array<const char*,5> legend;
    const char *info,*features,*options,*hint,*legendLabel,*visualHelp,*modeHelp,*keysHelp,*langHelp,*routeHelp;
};
inline constexpr std::array<Panel,3> panels{{
    {{"Gameplay","Visuals","Settings"},
     {"Features","Key bindings","Hitboxes","Route","Language","About"},
     {"Power","Bombs","Bullets","Lasers","Difficulty","Extra spell"},
     {"Enemy target","Body contact","Active bullets and lasers","Incoming threat","Player core / POC Y=128"},
     "Info","Controls","Autoplay options","Hint","Color key",
     "Hitboxes and POC work without Autoplay. Hide this menu to see them. F9 clears them.",
     "RAGE and 1CC temporarily override Humanizer. With Autoplay running, 1CC also blocks Autobomb.",
     "Select a key to change it. Hold mode requires both a checked box and the key held down.",
     "The menu language, shortcuts and visual settings are saved automatically.",
     "Autoplay previews up to 50 frames. Dodge and collection show a shorter direction forecast."},
    {{"Gra","Widok","Ustawienia"},
     {"Funkcje","Skróty","Hitboxy","Trasa","Język","O programie"},
     {"Moc","Bomby","Pociski","Lasery","Poziom","Karta Extra"},
     {"Cel dla strzałów","Kontakt z wrogiem","Aktywne pociski i lasery","Ostrzeżenie","Punkt gracza / POC Y=128"},
     "Informacje","Sterowanie","Opcje Autoplay","Wskazówka","Kolory",
     "Hitboxy i linia POC działają bez Autoplay. Ukryj menu, aby je zobaczyć. F9 je wyłącza.",
     "RAGE i 1CC wstrzymują Humanizer. Gdy działa Autoplay, 1CC blokuje też autobombę.",
     "Kliknij klawisz, aby go zmienić. W trybie Przytrzymaj zaznacz funkcję i trzymaj jej klawisz.",
     "Program automatycznie zapisuje język, skróty i ustawienia widoku.",
     "Autoplay pokazuje trasę do 50 klatek naprzód. Unik i zbieranie pokazują kierunek ruchu."},
    {{"Игра","Вид","Настройки"},
     {"Функции","Клавиши","Хитбоксы","Маршрут","Язык","О программе"},
     {"Сила","Бомбы","Пули","Лазеры","Сложность","Карта Extra"},
     {"Цель для выстрелов","Столкновение с врагом","Активные пули и лазеры","Предупреждение","Ядро игрока / POC Y=128"},
     "Информация","Управление","Параметры автоигры","Подсказка","Цвета",
     "Хитбоксы и линия POC работают без автоигры. Скройте меню, чтобы их увидеть. F9 выключает их.",
     "RAGE и 1CC временно отключают плавный ход. В автоигре 1CC блокирует автобомбу.",
     "Нажмите на клавишу для замены. В режиме удержания включите функцию и удерживайте клавишу.",
     "Язык, клавиши и настройки отображения сохраняются автоматически.",
     "Автоигра показывает маршрут на 50 кадров вперёд. Уклонение и сбор показывают направление."}
}};
inline const Panel& panel(Language language) { return panels[size_t(valid(int(language)))]; }
}

