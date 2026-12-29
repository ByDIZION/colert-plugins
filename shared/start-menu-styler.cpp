//@top
#define GUIDE L"https://github.com/ramensoftware/windows-11-start-menu-styling-guide"
#define EXAMPLE L"//TextBlock#UserTileNameText\n//  FontSize = 16\n"

// {2B9D6A10-7C44-4E0B-9A53-1D6C8E2F7A41}
constexpr GUID kAgentClass = { 0x2b9d6a10, 0x7c44, 0x4e0b, { 0x9a, 0x53, 0x1d, 0x6c, 0x8e, 0x2f, 0x7a, 0x41 } };
constexpr wchar_t kWindowClass[] = L"ColertStartMenuStyler";
constexpr bool kWinUi = false, kKeepIsland = true;
constexpr const wchar_t* kProcesses[] = { L"StartMenuExperienceHost.exe", L"SearchHost.exe" };
//@plugin
const wchar_t* const kName = T(L"Стили меню «Пуск»", L"Start menu styles");
constexpr int kHeight = 556;

constexpr Preset kPresets[] = {
    { L"Стекло", L"Glass", {} },
    { L"Морозное", L"Frosty", { .color = 0x171717, .radius = 10, .border = 1 } },
    { L"Сияние", L"Glow", { .background = kGlow, .color = 0x1C1C1C, .density = 100, .radius = 20, .border = 1 } },
    { L"Лёд", L"Ice", { .color = 0x8FB4D6, .density = 25, .radius = 26, .border = 1 } },
    { L"Закат", L"Sunset", { .background = kGradient, .color = 0xD2566E, .density = 85 } },
    { L"Хвоя", L"Pine", { .background = kAcrylic, .color = 0x1F5B3F, .density = 55, .border = 1 } },
    { L"По обоям", L"Wallpaper", { .background = kAcrylic, .tone = kWallpaper, .density = 55, .border = 1 } },
    { L"Сутки", L"Daytime", { .background = kGradient, .tone = kDaytime, .density = 85 } },
};

const wchar_t* WaitingText() { return T(L"Откройте меню «Пуск», и стиль применится", L"Open the Start menu and the style will apply"); }

std::wstring PluginRules(const std::wstring& process) {
    const Options& o = g_options;
    std::wstring s;
    // Меню «Пуск», панель телефона рядом с ним и окно поиска.
    if (o.background != kNative || o.border)
        s += L"Border#AcrylicBorder, Border#AppBorder, Border#AccentAppBorder\n" + Plate(o.radius);
    if (o.background != kNative) {
        s += L"Border#AcrylicOverlay, Border#LayerBorder, Border#AccentLayerBorder, Border#StartDropShadow, Border#RootGridDropShadow, "
             L"Border#RightCompanionDropShadow, Border#dropshadow, Border#DropShadow\n  Visibility = Collapsed\n";
        s += L"Border#BorderElement, Border#TaskbarSearchBackground\n  Background = #20FFFFFF\n  BorderThickness = 0\n  CornerRadius = " +
             std::to_wstring(std::min(o.radius, 16)) + L"\n";
    }
    if (o.menus && o.background != kNative)
        s += L"MenuFlyoutPresenter > Border, StartMenu.FolderModal > Grid > Border, ToolTip > ContentPresenter#LayoutRoot\n" + Plate(std::min(o.radius, 12));
    if (o.island && process == L"StartMenuExperienceHost.exe") s += L"Grid#TopLevelHeader\n  Colert.Split = " + std::to_wstring(o.island) + L"\n";
    if (o.island == 1 && process == L"StartMenuExperienceHost.exe")
        s += L"GridView#AllAppsGrid > Border > Grid > ScrollViewer > Border#Root > Grid > ScrollContentPresenter > ItemsPresenter > ItemsWrapGrid\n  Margin = 32,0,32,14\n"
             L"Grid#AllListHeading > TextBlock#AllListHeadingText\n  Margin = 43,6,12,7\nGrid#AllListHeading > DropDownButton#ViewSelectionButton\n  Margin = 0,0,32,0\n";
    s += Hide(o.hideA, L"Grid#TopLevelSuggestionsRoot, Grid#TopLevelSuggestionsContainer, Grid#NoTopLevelSuggestionsText, Grid#SuggestionsParentContainer, Grid#TopLevelSuggestionsListHeader, Grid#ShowMoreSuggestions");
    s += Hide(o.hideB, L"StartMenu.StartMenuCompanion#RightCompanion");
    s += Hide(o.hideC, L"TextBlock#UserTileNameText");
    return s + Hide(o.hideD, L"StartMenu.SearchBoxToggleButton, StartDocked.SearchBoxToggleButton");
}

void PluginWindows(bool) {}

void PluginWidgets() {
    g_titles.push_back({ 24, 330, T(L"Вид", L"Look") });
    Check(24, 354, &Options::border, T(L"Тонкая светлая рамка", L"Thin light border"));
    Check(24, 381, &Options::menus, T(L"Папки и меню в том же стиле", L"Same style for folders and menus"));
    g_titles.push_back({ 24, 416, T(L"Все приложения в новом меню", L"All apps in the new menu") });
    const wchar_t* places[] = { T(L"Снизу", L"Below"), T(L"Справа", L"On the right"), T(L"Скрыть", L"Hidden") };
    for (int i = 0; i < 3; i++) Choice(24 + i * 117, 440, 110, &Options::island, i, places[i]);
    g_titles.push_back({ 392, 376, T(L"Скрыть лишнее", L"Hide the extras") });
    Check(392, 400, &Options::hideA, T(L"Рекомендуем", L"Recommended"));
    Check(392, 427, &Options::hideB, T(L"Панель телефона", L"Phone panel"));
    Check(392, 454, &Options::hideC, T(L"Имя пользователя", L"User name"));
    Check(392, 481, &Options::hideD, T(L"Строку поиска в меню", L"Search box in the menu"));
}

RECT PreviewPart(const RECT& r, const Options&) {
    const int middle = (r.left + r.right) / 2;
    return { middle - S(17), r.top + S(3), middle + S(17), r.bottom - S(3) };
}

void PreviewDots(HDC dc, const RECT& part, const Options&) {
    for (int row = 0; row < 2; row++)
        for (int i = -1; i <= 1; i++) {
            const int x = (part.left + part.right) / 2 + S(i * 9), y = part.top + S(8 + row * 8);
            Round(dc, { x - S(2), y - S(2), x + S(2), y + S(2) }, RGB(255, 255, 255), RGB(255, 255, 255), 2);
        }
}
