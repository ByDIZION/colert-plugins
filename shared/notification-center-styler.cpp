//@top
#define GUIDE L"https://github.com/ramensoftware/windows-11-notification-center-styling-guide"
#define EXAMPLE L"//Grid#NotificationCenterGrid\n//  Opacity = 0.9\n"

// {A3E51C77-0D2F-4B96-8F1A-64C0B7D95E28}
constexpr GUID kAgentClass = { 0xa3e51c77, 0x0d2f, 0x4b96, { 0x8f, 0x1a, 0x64, 0xc0, 0xb7, 0xd9, 0x5e, 0x28 } };
constexpr wchar_t kWindowClass[] = L"ColertNotificationCenterStyler";
constexpr bool kWinUi = false, kKeepIsland = true;
constexpr const wchar_t* kProcesses[] = { L"ShellExperienceHost.exe", L"ShellHost.exe", L"explorer.exe" };
//@plugin
const wchar_t* const kName = T(L"Стили центра уведомлений", L"Notification center styles");
constexpr int kHeight = 556;

constexpr Preset kPresets[] = {
    { L"Стекло", L"Glass", { .accent = 1 } },
    { L"Морозное", L"Frosty", { .color = 0x171717, .radius = 10, .border = 1, .accent = 1 } },
    { L"Сияние", L"Glow", { .background = kGlow, .color = 0x1C1C1C, .density = 100, .radius = 20, .border = 1, .accent = 1 } },
    { L"Лёд", L"Ice", { .color = 0x8FB4D6, .density = 25, .radius = 26, .border = 1, .accent = 1 } },
    { L"Закат", L"Sunset", { .background = kGradient, .color = 0xD2566E, .density = 85, .accent = 1 } },
    { L"Хвоя", L"Pine", { .background = kAcrylic, .color = 0x1F5B3F, .density = 55, .border = 1, .accent = 1 } },
    { L"По обоям", L"Wallpaper", { .background = kAcrylic, .tone = kWallpaper, .density = 55, .border = 1, .accent = 1 } },
    { L"Сутки", L"Daytime", { .background = kGradient, .tone = kDaytime, .density = 85, .accent = 1 } },
};

const wchar_t* WaitingText() { return T(L"Откройте центр уведомлений, и стиль применится", L"Open the notification center and the style will apply"); }

std::wstring PluginRules(const std::wstring& process) {
    const Options& o = g_options;
    std::wstring s;
    if (process == L"explorer.exe") {
        // Из всего, что рисует Проводник, сюда относятся выбор раскладки и окошко громкости.
        if (!o.menus || (o.background == kNative && !o.border)) return s;
        s += L"WindowsInternal.ComposableShell.Experiences.TextInput.Common.InputSwitcher > ContentControl > ContentPresenter > Grid, Grid#ConfirmatorMainGrid\n" + Plate(std::min(o.radius, 12));
        if (o.background != kNative)
            s += L"WindowsInternal.ComposableShell.Experiences.TextInput.Common.InputSwitcher > ContentControl > ContentPresenter > Grid > Grid\n  Background = Transparent\n";
        return s;
    }
    // Уведомления, календарь, быстрые настройки и плеер.
    if (o.background != kNative || o.border)
        s += L"Grid#NotificationCenterGrid, Grid#CalendarCenterGrid, Grid#ControlCenterRegion, Grid#MediaTransportControlsRegion\n" + Plate(o.radius);
    if (o.background != kNative) {
        // Свои заливки внутри, под которыми стекла не было бы видно.
        s += L"ScrollViewer#CalendarControlScrollViewer, Border#CalendarHeaderMinimizedOverlay, ActionCenter.FocusSessionControl > Grid#FocusGrid, "
             L"Grid#L1Grid > Border, Grid#MediaTransportControlsRoot, ContentPresenter#PageContent, ContentPresenter#PageContent > Grid > Border, "
             L"QuickActions.ControlCenter.AccessibleWindow#PageWindow > ContentPresenter > Grid#FullScreenPageRoot, "
             L"QuickActions.ControlCenter.AccessibleWindow#PageWindow > ContentPresenter > Grid#FullScreenPageRoot > ContentPresenter#PageHeader, "
             L"ScrollViewer#ListContent, ActionCenter.FlexibleToastView#FlexibleNormalToastView\n  Background = Transparent\n";
        s += L"Grid#FooterGrid\n  BorderThickness = 0\n";
    }
    if (o.accent) s += L"Border#ToastBackgroundBorder, Border#ToastBackgroundBorder2\n" + Plate(std::min(o.radius, 15));
    if (o.menus && o.background != kNative) s += L"MenuFlyoutPresenter > Border, Border#JumpListRestyledAcrylic\n" + Plate(std::min(o.radius, 12));
    s += Hide(o.hideA, L"ActionCenter.FocusSessionControl");
    s += Hide(o.hideB, L"Grid#MediaTransportControlsRegion");
    s += Hide(o.hideC, L"Microsoft.UI.Xaml.Controls.PipsPager#QuickActionsPager");
    return s + Hide(o.hideD, L"ScrollBar#VerticalScrollBar");
}

void PluginWindows(bool) {}

void PluginWidgets() {
    g_titles.push_back({ 24, 330, T(L"Вид", L"Look") });
    Check(24, 354, &Options::border, T(L"Тонкая светлая рамка", L"Thin light border"));
    Check(24, 381, &Options::accent, T(L"Всплывающие уведомления в том же стиле", L"Same style for pop-up notifications"));
    Check(24, 408, &Options::menus, T(L"Раскладка, громкость и меню значков", L"Layout switcher, volume, icon menus"));
    g_titles.push_back({ 392, 376, T(L"Скрыть лишнее", L"Hide the extras") });
    Check(392, 400, &Options::hideA, T(L"Фокусировку под календарём", L"Focus under the calendar"));
    Check(392, 427, &Options::hideB, T(L"Плеер над быстрыми настройками", L"Player above quick settings"));
    Check(392, 454, &Options::hideC, T(L"Точки переключения страниц", L"Page dots"));
    Check(392, 481, &Options::hideD, T(L"Полосу прокрутки", L"Scroll bar"));
}

RECT PreviewPart(const RECT& r, const Options&) { return { r.right - S(27), r.top + S(3), r.right - S(3), r.bottom - S(3) }; }

void PreviewDots(HDC dc, const RECT& part, const Options&) {
    for (int i = 0; i < 3; i++) {
        const int y = part.top + S(6 + i * 6);
        Round(dc, { part.left + S(4), y - S(1), part.right - S(i == 2 ? 10 : 4), y + S(1) }, RGB(255, 255, 255), RGB(255, 255, 255), 2);
    }
}
