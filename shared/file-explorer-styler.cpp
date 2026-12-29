//@top
#define GUIDE L"https://github.com/ramensoftware/windows-11-file-explorer-styling-guide"
#define EXAMPLE L"//Grid#TabContainer > ContentPresenter > StackPanel > TextBlock\n//  FontSize = 13\n"

// {5C8E3B94-1F27-4D60-B3A8-7E92D41C6F05}
constexpr GUID kAgentClass = { 0x5c8e3b94, 0x1f27, 0x4d60, { 0xb3, 0xa8, 0x7e, 0x92, 0xd4, 0x1c, 0x6f, 0x05 } };
constexpr wchar_t kWindowClass[] = L"ColertFileExplorerStyler";
constexpr bool kWinUi = true, kKeepIsland = true;
constexpr const wchar_t* kProcesses[] = { L"explorer.exe", L"explorer.exe", L"explorer.exe" };  // окна папок бывают в разных процессах
//@plugin
const wchar_t* const kName = T(L"Стили Проводника", L"File Explorer styles");
constexpr int kHeight = 556;

constexpr Preset kPresets[] = {
    { L"Стекло", L"Glass", { .radius = 6, .noLine = 1 } },
    { L"Морозное", L"Frosty", { .color = 0x171717, .density = 30, .radius = 10, .border = 1, .noLine = 1 } },
    { L"Сияние", L"Glow", { .background = kGlow, .color = 0x1C1C1C, .density = 10, .radius = 16, .border = 1, .noLine = 1 } },
    { L"Лёд", L"Ice", { .color = 0x8FB4D6, .density = 25, .radius = 16, .border = 1, .noLine = 1 } },
    { L"Закат", L"Sunset", { .background = kGradient, .color = 0xD2566E, .density = 45, .radius = 8, .noLine = 1, .accent = 1 } },
    { L"Хвоя", L"Pine", { .background = kAcrylic, .color = 0x1F5B3F, .density = 45, .radius = 8, .border = 1, .noLine = 1, .accent = 1 } },
    { L"По обоям", L"Wallpaper", { .background = kAcrylic, .tone = kWallpaper, .density = 45, .radius = 8, .border = 1, .noLine = 1, .accent = 1 } },
    { L"Сутки", L"Daytime", { .background = kGradient, .tone = kDaytime, .density = 45, .radius = 8, .noLine = 1, .accent = 1 } },
};

const wchar_t* WaitingText() { return T(L"Откройте любую папку, и стиль применится", L"Open any folder and the style will apply"); }

// Подложку под окном рисует сама Windows, и только одного из своих видов. Цвет кладём поверх неё.
std::wstring Tint() {
    const Options& o = g_options;
    const double d = o.density / 100.0;
    switch (o.background) {
        case kClear: return L"Transparent";
        case kGradient: return L"gradient(" + Hex(g_tone, d) + L", " + Hex(Partner(g_tone), d) + L")";
        default: return Hex(g_tone, d);
    }
}

bool LightTheme() {
    DWORD light = 0, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light != 0;
}

std::wstring PluginRules(const std::wstring&) {
    const Options& o = g_options;
    const std::wstring radius = L"  CornerRadius = " + std::to_wstring(o.radius) + L"\n", edge = o.border ? std::wstring(L"  BorderThickness = 1\n  BorderBrush = ") + Edge() + L"\n" : L"";
    std::wstring s;
    if (o.background != kNative) {
        s += L"TabView#TabView > Grid, FileExplorerExtensions.CommandBarControl_Wave1 > Grid, Grid#CommandBarControlRootGrid, Grid#NavigationBarControlGrid\n  Background = " + Tint() + L"\n";
        s += L"CommandBar#FileExplorerCommandBar, CommandBar#FileExplorerSecondaryCommandBar\n  Background = Transparent\n";
        s += L"Grid#HomeViewRootGrid, FileExplorerExtensions.GalleryViewControl#GalleryViewControl > Grid, Grid#GalleryRootGrid, Grid#DetailsViewControlRootGrid\n  Background = " +
             (o.island ? Tint() : L"Transparent") + L"\nStackPanel#DetailsViewThumbnail > Grid\n  Background = Transparent\n";
        s += L"TabViewItem > Grid#LayoutRoot > Canvas > Path#SelectedBackgroundPath\n  Fill = " +
             (o.accent ? Hex(Light(g_tone) < 0.6 ? Mix(g_tone, 0xFFFFFF, 0.3) : g_tone, 0.6) : std::wstring(L"#40808080")) + L"\n";
        s += L"FileExplorerExtensions.AddressBarControl > Grid#PART_LayoutRoot, AutoSuggestBox#FileExplorerSearchBox > Grid#LayoutRoot > TextBox > Grid > Border#BorderElement\n"
             L"  Background = #28808080\n" + radius + edge;
        if (o.menus) {
            // Прозрачными эти меню Windows делать не умеет, поэтому только цвет.
            const bool light = LightTheme();
            s += L"CommandBarOverflowPresenter#SecondaryItemsControl > Grid#LayoutRoot, MenuFlyoutPresenter > Border, ToolTip\n  Background = " +
                 Hex(Mix(light ? 0xF9F9F9 : 0x242424, g_tone, light ? 0.15 : 0.35)) + L"\n  CornerRadius = " + std::to_wstring(std::min(o.radius, 12)) + L"\n" + edge;
            s += L"Grid#OuterOverflowContentRootV2\n  CornerRadius = " + std::to_wstring(std::min(o.radius, 12)) + L"\n";
        }
    }
    s += Hide(o.noLine, L"Border#BottomBorderLine, Border#LeftBottomBorderLine, Border#RightBottomBorderLine");
    if (o.noLine) s += L"FileExplorerExtensions.CommandBarControl_Wave1 > Grid, Grid#CommandBarControlRootGrid\n  BorderThickness = 0\n";
    s += Hide(o.hideA, L"CommandBar#FileExplorerSecondaryCommandBar");
    s += Hide(o.hideB, L"AutoSuggestBox#FileExplorerSearchBox");
    if (o.hideB) s += L"Grid#FileExplorerAddressBarGrid\n  Grid.ColumnSpan = 2\n";
    s += Hide(o.hideC, L"AppBarSeparator");
    return s + Hide(o.hideD, L"TabViewItem > Grid#LayoutRoot > Grid#TabContainer > Viewbox#IconBox");
}

// Подложка окон папок: размытие (3) или мягкий цвет обоев (2). В Windows по умолчанию 4, и только под вкладками.
std::set<HWND> g_seen;
std::map<HWND, bool> g_folders;  // какие окна изменили; true, если подложка была под всем окном

bool IsFolder(HWND w) {
    wchar_t name[32];
    // У старых окон, например Панели управления, шапка нарисована иначе, их не трогаем.
    return GetClassNameW(w, name, 32) && wcscmp(name, L"CabinetWClass") == 0 && IsWindowVisible(w) && !FindWindowExW(w, nullptr, L"WorkerW", nullptr);
}

void DressFolder(HWND w, bool on) {
    const Options& o = g_options;
    on = on && o.background != kNative;
    const auto old = g_folders.find(w);
    if (!on && old == g_folders.end()) return;
    const bool whole = on && o.island, was = old != g_folders.end() && old->second;
    const int kind = !on ? 4 : o.background == kGlow ? 2 : 3;
    DwmSetWindowAttribute(w, 38, &kind, sizeof kind);
    if (whole) {
        const MARGINS all = { -1, -1, -1, -1 };
        DwmExtendFrameIntoClientArea(w, &all);
    } else if (was) {
        // Проводник сам вернёт размеры подложки, когда узнает, что оформление окон изменилось.
        SendMessageTimeoutW(w, WM_DWMCOMPOSITIONCHANGED, 0, 0, SMTO_ABORTIFHUNG, 300, nullptr);
        SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED | SWP_ASYNCWINDOWPOS);
    }
    if (whole != was) RedrawWindow(w, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
    if (on) g_folders[w] = whole;
    else g_folders.erase(w);
}

void CALLBACK FolderEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG, DWORD, DWORD) {
    if (object != OBJID_WINDOW || !w) return;
    if (event == EVENT_OBJECT_DESTROY) g_folders.erase(w), g_seen.erase(w);
    else if (IsFolder(w)) {
        if (!g_seen.contains(w)) PostMessageW(g_window, WM_FRESH, 0, 0);
        g_seen.insert(w);
        DressFolder(w, true);
    }
}

void PluginWindows(bool on) {
    static std::vector<HWINEVENTHOOK> hooks;
    if (on && hooks.empty())
        for (const auto& [first, last] : { std::pair<DWORD, DWORD>{ EVENT_OBJECT_DESTROY, EVENT_OBJECT_SHOW }, { EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND }, { EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE } })
            hooks.push_back(SetWinEventHook(first, last, nullptr, FolderEvent, 0, 0, WINEVENT_OUTOFCONTEXT));
    if (!on) {
        for (const HWINEVENTHOOK h : hooks) UnhookWinEvent(h);
        hooks.clear();
    }
    EnumWindows([](HWND w, LPARAM on) -> BOOL {
        if (IsFolder(w)) DressFolder(w, on != 0);
        return TRUE;
    }, on);
}

void PluginWidgets() {
    g_titles.push_back({ 24, 328, T(L"Прозрачность", L"Transparency") });
    Choice(24, 352, 168, &Options::island, 0, T(L"Верх окна", L"Top of the window"));
    Choice(200, 352, 168, &Options::island, 1, T(L"Всё окно", L"Whole window"));
    Check(24, 400, &Options::border, T(L"Рамка у строк адреса и поиска", L"Border on the address and search boxes"));
    Check(24, 427, &Options::accent, T(L"Вкладка в цвет окна", L"Tint the active tab"));
    Check(24, 454, &Options::menus, T(L"Меню и подсказки в том же цвете", L"Same color for menus and tooltips"));
    g_titles.push_back({ 392, 376, T(L"Скрыть лишнее", L"Hide the extras") });
    Check(392, 400, &Options::noLine, T(L"Линии между строками", L"Lines between rows"));
    Check(392, 427, &Options::hideA, T(L"Кнопку «Сведения»", L"Details button"));
    Check(392, 454, &Options::hideB, T(L"Строку поиска", L"Search box"));
    Check(392, 481, &Options::hideC, T(L"Чёрточки между кнопками", L"Separators between buttons"));
    Check(392, 508, &Options::hideD, T(L"Значки на вкладках", L"Tab icons"));
}

RECT PreviewPart(const RECT& r, const Options&) { return { r.left + S(7), r.top + S(3), r.right - S(7), r.bottom - S(3) }; }

void PreviewDots(HDC dc, const RECT& part, const Options&) {
    const COLORREF white = RGB(255, 255, 255);
    Round(dc, { part.left + S(5), part.top + S(5), part.left + S(19), part.top + S(8) }, white, white, 2);
    for (int i = 0; i < 3; i++) Round(dc, { part.left + S(5 + i * 14), part.top + S(13), part.left + S(13 + i * 14), part.top + S(19) }, white, white, 2);
}
