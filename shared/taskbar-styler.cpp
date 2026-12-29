//@top
#define GUIDE L"https://github.com/ramensoftware/windows-11-taskbar-styling-guide"
#define EXAMPLE L"//TextBlock#TimeInnerTextBlock\n//  Foreground = #FFFFD54A\n"

// {6E0F4C2B-93B1-4B7C-8D0E-5C1F2A7B9D34}
constexpr GUID kAgentClass = { 0x6e0f4c2b, 0x93b1, 0x4b7c, { 0x8d, 0x0e, 0x5c, 0x1f, 0x2a, 0x7b, 0x9d, 0x34 } };
constexpr wchar_t kWindowClass[] = L"ColertTaskbarStyler";
constexpr bool kWinUi = false, kKeepIsland = false;
constexpr const wchar_t* kProcesses[] = { L"explorer.exe" };
//@plugin
const wchar_t* const kName = T(L"Стили панели задач", L"Taskbar styles");
constexpr int kHeight = 640;

constexpr Preset kPresets[] = {
    { L"Стекло", L"Glass", { .noLine = 1 } },
    { L"Сияние", L"Glow", { .background = kGlow, .color = 0x1C1C1C, .density = 100, .border = 1, .island = 1, .side = 240, .round = 1 } },
    { L"Морозное", L"Frosty", { .color = 0x171717, .radius = 10, .border = 1, .island = 1, .side = 240, .round = 1 } },
    { L"Лёд", L"Ice", { .color = 0x8FB4D6, .density = 25, .radius = 23, .border = 1, .island = 1, .side = 320, .round = 1, .accent = 1 } },
    { L"Закат", L"Sunset", { .background = kGradient, .color = 0xD2566E, .density = 85, .accent = 1 } },
    { L"Хвоя", L"Pine", { .background = kAcrylic, .color = 0x1F5B3F, .density = 55, .border = 1, .island = 1, .side = 8, .round = 1, .accent = 1 } },
    { L"По обоям", L"Wallpaper", { .background = kAcrylic, .tone = kWallpaper, .density = 55, .border = 1, .island = 1, .side = 120, .round = 1, .accent = 1 } },
    { L"Сутки", L"Daytime", { .background = kGradient, .tone = kDaytime, .density = 85, .accent = 1 } },
};

const wchar_t* WaitingText() { return T(L"Жду панель задач", L"Waiting for the taskbar"); }

// Остров: вокруг панели пустое место. Боковой отступ применяется по-разному: до середины 2026 года
// часы и значки были отдельным соседом панели, в новых сборках Windows они стали её последним элементом.
std::wstring Island() {
    constexpr int gap = 2;
    const std::wstring m = std::to_wstring(g_options.side), g = std::to_wstring(gap), z = L",";
    const std::wstring moved = L"  Margin = " + m + z + g + L",-" + m + z + g + L"\n", repeater = L"ItemsRepeater#TaskbarFrameRepeater > ";
    return L"! Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n"
           L"Taskbar.TaskbarFrame\n  Width = Auto\n  HorizontalAlignment = Stretch\n  Margin = " + m + L",0," + m + L",0\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid\n  Margin = 0," + g + L",0," + g + L"\n"
           L"SystemTray.SystemTrayFrame\n  Margin = 0," + g + z + m + z + g + L"\n  Height = Auto\n  VerticalAlignment = Stretch\n"
           L"? Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid\n  Margin = " + m + z + g + z + m + z + g + L"\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid > ItemsRepeater#TaskbarFrameRepeater\n  Margin = 0,0," + std::to_wstring(2 * g_options.side) + L",0\n" +
           repeater + L"Taskbar.ExperienceToggleButton, " + repeater + L"Taskbar.TaskListButton, " + repeater + L"Taskbar.OverflowToggleButton, " +
           repeater + L"Taskbar.AugmentedEntryPointButton\n" + moved +
           L"Taskbar.TaskbarExtensionElement\n  Margin = " + m + L",0,-" + m + L",0\n"
           L"Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame ^2\n  Margin = " + std::to_wstring(g_options.side + 58) + L",0,-" +
           std::to_wstring(2 * g_options.side) + L",0\n  HorizontalAlignment = Right\n"
           L"Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n  Margin = 0," + g + z + m + z + g + L"\n"
           L"*\nGrid#SystemTrayFrameGrid, StackPanel#SystemTrayFrameGrid\n  Colert.CenterY = Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid\n";
}

std::wstring PluginRules(const std::wstring&) {
    const Options& o = g_options;
    std::wstring s;
    if (o.background != kNative || o.island) {
        std::wstring plate = Plate(o.island ? o.radius : 0);
        if (o.island && o.background == kNative) plate += L"  Background = <AcrylicBrush TintColor=\"#202020\" TintOpacity=\"0.8\" FallbackColor=\"#202020\"/>\n";
        s += L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid\n" + plate;
        s += L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > Rectangle#BackgroundFill\n  Fill = Transparent\n";
    }
    if (o.island) s += Island();
    s += Hide(o.noLine || o.island, L"Rectangle#BackgroundStroke");
    if (o.menus && o.background != kNative) {
        s += L"Taskbar.TaskbarBackground#HoverFlyoutBackgroundControl > Grid > Rectangle#BackgroundFill\n  Fill = Transparent\n";
        s += L"Grid#HoverFlyoutGrid > Border#HoverFlyoutBackground, MenuFlyoutPresenter > Border, Border#OverflowFlyoutBackgroundBorder\n" + Plate(std::min(o.radius, 15));
    }
    if (o.round) s += L"Border#BackgroundElement\n  CornerRadius = 10\n";
    if (o.accent) {
        const int accent = Light(g_tone) < 0.6 ? Mix(g_tone, 0xFFFFFF, 0.55) : g_tone;
        s += L"Rectangle#RunningIndicator\n  Fill = " + Hex(accent) + L"\n";
    }
    if (o.text) {
        s += L"TextBlock#TimeInnerTextBlock, TextBlock#DateInnerTextBlock, TextBlock#InnerTextBlock, TextBlock#LabelControl, TextBlock#SearchBoxTextBlock\n";
        s += o.text == 1 ? L"  Foreground = #FFFFFFFF\n" : L"  Foreground = #FF101010\n";
    }
    s += Hide(o.noDate, L"TextBlock#DateInnerTextBlock");
    s += Hide(o.noChevron, L"SystemTray.Stack#NotifyIconStack");
    s += Hide(o.noLanguage, L"SystemTray.Stack#NonActivatableStack");
    return s + Hide(o.noCorner, L"SystemTray.Stack#ShowDesktopStack");
}

void PluginWindows(bool) {}

void PluginWidgets() {
    Slider(366, &Options::side, 600, T(L"По бокам", L"Side gap"), L"");
    g_titles.push_back({ 24, 328, T(L"Форма", L"Shape") });
    Choice(24, 352, 168, &Options::island, 0, T(L"Полоса", L"Strip"));
    Choice(200, 352, 168, &Options::island, 1, T(L"Остров", L"Island"));
    g_titles.push_back({ 24, 394, T(L"Кнопки", L"Buttons") });
    Choice(24, 418, 168, &Options::round, 0, T(L"Обычные", L"Regular"));
    Choice(200, 418, 168, &Options::round, 1, T(L"Круглые", L"Rounded"));
    g_titles.push_back({ 392, 394, T(L"Часы и значки", L"Clock and icons") });
    const wchar_t* texts[] = { T(L"Сами", L"Auto"), T(L"Белые", L"White"), T(L"Чёрные", L"Black") };
    for (int i = 0; i < 3; i++) Choice(392 + i * 117, 418, 110, &Options::text, i, texts[i]);
    Check(24, 464, &Options::border, T(L"Тонкая светлая рамка", L"Thin light border"));
    Check(24, 491, &Options::menus, T(L"Окошки над панелью в том же стиле", L"Same style for taskbar pop-ups"));
    Check(24, 518, &Options::accent, T(L"Полоски приложений в цвет панели", L"Tint the app indicators"));
    Check(24, 545, &Options::noLine, T(L"Убрать линию над панелью", L"Remove the line above the taskbar"));
    Check(392, 464, &Options::noDate, T(L"Скрыть дату", L"Hide the date"));
    Check(392, 491, &Options::noChevron, T(L"Скрыть стрелку у значков", L"Hide the tray arrow"));
    Check(392, 518, &Options::noLanguage, T(L"Скрыть язык", L"Hide the language"));
    Check(392, 545, &Options::noCorner, T(L"Убрать угол «Показать рабочий стол»", L"Remove the Show desktop corner"));
}

RECT PreviewPart(const RECT& r, const Options& o) {
    if (!o.island) return { r.left, r.bottom - S(14), r.right, r.bottom };
    const int side = S(3 + std::min(o.side, 320) / 32);
    return { r.left + side, r.bottom - S(17), r.right - side, r.bottom - S(4) };
}

void PreviewDots(HDC dc, const RECT& part, const Options& o) {
    const int middle = (part.left + part.right) / 2, y = (part.top + part.bottom) / 2;
    for (int i = -1; i <= 1; i++) Round(dc, { middle + S(i * 9 - 3), y - S(3), middle + S(i * 9 + 3), y + S(3) }, RGB(255, 255, 255), RGB(255, 255, 255), o.round ? 6 : 2);
}
