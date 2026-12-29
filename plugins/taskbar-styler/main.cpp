/*colert
id = "taskbar-styler"
name = "Windows 11 Стили Панели Задач"
version = "1.1.0"
kind = "plugin"
summary = "Стеклянная, цветная или парящая островом панель задач. Умеет подстраиваться под обои и время суток"
author = "dizion"
license = "GPL-3.0-or-later"
homepage = "https://github.com/ByDIZION/colert-plugins/blob/main/plugins/taskbar-styler/main.cpp"
tags = ["панель задач", "прозрачность", "стекло", "остров", "док", "тема", "оформление", "обои", "taskbar", "styler", "dock", "glass", "theme"]
libs = ["oleaut32", "uuid", "windowscodecs", "comdlg32", "dwmapi", "ntdll"]
description = """
Меняет вид панели задач Windows 11: фон, форму, цвет, часы и значки. Всё применяется сразу, перезагрузка не нужна.

• Восемь готовых стилей, каждый можно подправить под себя.
• «Остров»: панель с круглыми углами отрывается от краёв экрана, ширина настраивается.
• «Стекло» и «Сияние» размывают то, что за панелью. «Сияние» ещё и берёт оттуда цвет.
• Цвет сам подстраивается под обои или меняется в течение дня.
• Можно скрыть линию сверху, дату, стрелку, язык и угловую полоску.
• «Свои правила» для тех, кто знает, как устроена панель: подойдут названия элементов из [этого справочника](https://github.com/ramensoftware/windows-11-taskbar-styling-guide).

Настройки открываются кнопкой «Настроить» в Colert. Если остановить или удалить плагин, всё станет как было.

Нужна Windows 11 версии 22H2 или новее. Не включайте вместе с TranslucentTB и модом Windows 11 Taskbar Styler: они меняют то же самое.

Идея и названия элементов взяты у мода [Windows 11 Taskbar Styler](https://windhawk.net/mods/windows-11-taskbar-styler), его автор m417z. Код написан заново.
"""
changes = """
1.1.0 (29.12.2026)
- Новое название.
- Остров теперь не во всю ширину: отступ по бокам настраивается.
- Новые фоны «Стекло» и «Сияние», новые стили «Морозное» и «Лёд».
- Настраиваются скругление и светлая рамка.
- Миниатюры окон и меню над панелью могут быть в том же стиле.
- Плагин появился в каталоге.

1.0.0 (29.12.2026)
- Первая версия.
"""
*/

// Плагин состоит из двух частей в одном файле.
//   Настройщик работает в процессе Colert: окно, цвета, правила.
//   Помощник работает внутри процесса Windows, который рисует нужную часть экрана: получает от Windows дерево её
//   элементов и меняет их свойства.
// Помощника загружает сама Windows через интерфейс диагностики XAML, которым пользуется и Visual Studio.
// Функции системы плагин не перехватывает, а перед изменением запоминает прежнее значение и потом возвращает его.
//
// Файл собран из shared/styler.cpp и своей части: python tools/bundle.py

#include <initguid.h>
#include <objbase.h>
#include <ocidl.h>
#include <oleauto.h>
#include <inspectable.h>
#include <winstring.h>
#include <xamlom.h>
#include <aclapi.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <winternl.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

#define GUIDE L"https://github.com/ramensoftware/windows-11-taskbar-styling-guide"
#define EXAMPLE L"//TextBlock#TimeInnerTextBlock\n//  Foreground = #FFFFD54A\n"

// {6E0F4C2B-93B1-4B7C-8D0E-5C1F2A7B9D34}
constexpr GUID kAgentClass = { 0x6e0f4c2b, 0x93b1, 0x4b7c, { 0x8d, 0x0e, 0x5c, 0x1f, 0x2a, 0x7b, 0x9d, 0x34 } };
constexpr wchar_t kWindowClass[] = L"ColertTaskbarStyler";
constexpr const wchar_t* kProcesses[] = { L"explorer.exe" };

HMODULE ThisModule() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&kAgentClass), &module);
    return module;
}

std::wstring Wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::string Narrow(const std::wstring& w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string ReadAll(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::string data(std::min<DWORD>(GetFileSize(f, nullptr), 1u << 20), 0);
    DWORD got = 0;
    ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &got, nullptr);
    CloseHandle(f);
    data.resize(got);
    return data;
}

void WriteAll(const std::wstring& path, const std::string& data, DWORD how = CREATE_ALWAYS) {
    HANDLE f = CreateFileW(path.c_str(), how == OPEN_ALWAYS ? FILE_APPEND_DATA : GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, how, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(f);
}

std::wstring Trim(const std::wstring& s) {
    const size_t a = s.find_first_not_of(L" \t\r\n\xFEFF"), b = s.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}

std::vector<std::wstring> Split(const std::wstring& s, wchar_t by) {
    std::vector<std::wstring> parts;
    size_t at = 0;
    for (;;) {
        const size_t end = s.find(by, at);
        parts.push_back(Trim(s.substr(at, end == std::wstring::npos ? end : end - at)));
        if (end == std::wstring::npos) return parts;
        at = end + 1;
    }
}

// Общая память настройщика и помощника. Помощник может работать в процессе без доступа к файлам пользователя,
// поэтому и правила, и журнал передаются здесь.
struct Channel {
    wchar_t style[1 << 16];
    volatile LONG logged;
    wchar_t log[1 << 15];
};
enum Link { kSection, kReady, kApply, kStop, kGone, kOwner, kLinks };

// ================================================================ Помощник

namespace agent {

template <class T>
struct Ptr {
    T* p = nullptr;
    Ptr() = default;
    Ptr(const Ptr&) = delete;
    Ptr& operator=(const Ptr&) = delete;
    ~Ptr() { Reset(); }
    void Reset() {
        if (T* old = std::exchange(p, nullptr)) old->Release();
    }
    T* operator->() const { return p; }
};

struct Bstr {
    BSTR s;
    explicit Bstr(const std::wstring& text) : s(SysAllocStringLen(text.data(), static_cast<UINT>(text.size()))) {}
    ~Bstr() { SysFreeString(s); }
};

struct Step {
    std::wstring type, name;
};
struct Rule {
    std::vector<Step> path;  // от предка к самому элементу
    std::vector<std::pair<std::wstring, std::wstring>> values;
    int up = 0;              // значения получает предок, на столько ступеней выше найденного элемента
    std::wstring condition;  // путь к элементу, который должен быть (или не быть) в дереве
    bool present = true;
};
struct Saved {
    unsigned index = 0;
    bool local = false;  // значение стояло на самом элементе, его надо вернуть, а не просто убрать наше
    // Держим сам объект, а не его номер: номера Windows забывает и отдаёт другим объектам.
    std::shared_ptr<IInspectable> before;
    std::wstring now;
    std::shared_ptr<struct Fill> fill;  // только у фона
};
struct Element {
    std::wstring type, name;
    InstanceHandle parent = 0;
    std::map<std::wstring, Saved> saved;
    std::map<std::wstring, std::wstring> given;  // значения от правил с «^»
};
struct Condition {
    std::vector<Step> path;
    bool known = false, seen = false;
};

std::atomic<long> g_objects = 0;
std::mutex g_lock;
std::map<InstanceHandle, Element> g_tree;
std::vector<Rule> g_rules;
std::atomic<bool> g_force = false;  // выставить значения заново, даже если мы их уже ставили
std::map<std::wstring, Condition> g_conditions;
HANDLE g_link[kLinks];
Channel* g_channel;
std::atomic<int> g_seen = 0, g_changed = 0, g_failed = 0;

Ptr<IVisualTreeService3> g_service;
Ptr<IXamlDiagnostics> g_diagnostics;

void Log(const std::wstring& text) {
    static std::mutex lock;
    std::lock_guard guard(lock);
    const LONG at = g_channel->logged, room = static_cast<LONG>(std::size(g_channel->log)) - at - 1;
    const LONG n = std::min<LONG>(room, static_cast<LONG>(text.size()));
    if (n <= 0) return;
    std::copy_n(text.data(), n, g_channel->log + at);
    g_channel->log[at + n] = L'\n';
    InterlockedExchange(&g_channel->logged, at + n + 1);
}

std::wstring Code(HRESULT hr) {
    wchar_t code[16];
    swprintf(code, 16, L"%08lX", static_cast<unsigned long>(hr));
    return code;
}

std::vector<Step> ParsePath(const std::wstring& text) {
    std::vector<Step> path;
    for (const std::wstring& part : Split(text, L'>')) {
        const size_t hash = part.find(L'#');
        path.push_back({ part.substr(0, hash), hash == std::wstring::npos ? L"" : part.substr(hash + 1) });
    }
    return path;
}

// Правила: строка без отступа это путь к элементу, под ней строки с отступом «Свойство = значение».
// «? путь» и «! путь»: дальше правила для случая, когда такой элемент есть или его нет. «*» снимает условие.
// «путь ^2»: значения получит предок на две ступени выше.
std::vector<Rule> ParseRules(const std::wstring& text) {
    std::vector<Rule> rules;
    std::wstring condition;
    bool present = true;
    size_t first = 0;  // начало группы: один список свойств может относиться к нескольким путям через запятую
    for (const std::wstring& raw : [&] {
             std::vector<std::wstring> lines;
             size_t at = 0;
             while (at < text.size()) {
                 const size_t end = std::min(text.find(L'\n', at), text.size());
                 lines.push_back(text.substr(at, end - at));
                 at = end + 1;
             }
             return lines;
         }()) {
        const std::wstring line = Trim(raw);
        if (line.empty() || line.starts_with(L"//")) continue;
        if (raw[0] == L' ' || raw[0] == L'\t') {
            const size_t eq = line.find(L'=');
            if (eq == std::wstring::npos) {
                Log(L"Непонятная строка: " + line);
                continue;
            }
            for (size_t i = first; i < rules.size(); i++) rules[i].values.emplace_back(Trim(line.substr(0, eq)), Trim(line.substr(eq + 1)));
            continue;
        }
        first = rules.size();
        if (line[0] == L'?' || line[0] == L'!' || line == L"*") {
            condition = Trim(line.substr(1));
            present = line[0] == L'?';
            continue;
        }
        for (const std::wstring& one : Split(line, L',')) {
            Rule rule;
            const size_t up = one.find(L'^');
            if (up != std::wstring::npos) rule.up = _wtoi(one.c_str() + up + 1);
            rule.path = ParsePath(Trim(one.substr(0, up)));
            rule.condition = condition;
            rule.present = present;
            rules.push_back(rule);
        }
    }
    return rules;
}

bool Matches(const Step& step, const Element& e) {
    if (!step.name.empty() && step.name != e.name) return false;
    if (step.type.empty() || step.type == L"*" || step.type == e.type) return true;
    // Короткое имя Rectangle подходит к Windows.UI.Xaml.Shapes.Rectangle.
    return step.type.find(L'.') == std::wstring::npos && e.type.size() > step.type.size() && e.type.ends_with(step.type) &&
           e.type[e.type.size() - step.type.size() - 1] == L'.';
}

// Вызывать под g_lock.
bool Fits(const std::vector<Step>& path, InstanceHandle at) {
    for (size_t i = path.size(); i-- > 0;) {
        const auto it = g_tree.find(at);
        if (it == g_tree.end() || !Matches(path[i], it->second)) return false;
        at = it->second.parent;
    }
    return true;
}

// Вызывать под g_lock. В raised попадают предки, которым достались значения этого элемента.
std::map<std::wstring, std::wstring> Wanted(InstanceHandle handle, std::vector<InstanceHandle>& raised) {
    for (auto& [text, c] : g_conditions) {
        if (c.seen || !Fits(c.path, handle)) continue;
        c.seen = true;
        if (!c.known) SetEvent(g_link[kApply]);  // раскладка оказалась другой, применим правила заново
    }
    std::map<std::wstring, std::wstring> wanted;
    for (const Rule& rule : g_rules) {
        if (!rule.condition.empty() && g_conditions[rule.condition].known != rule.present) continue;
        if (!Fits(rule.path, handle)) continue;
        if (!rule.up) {
            for (const auto& [name, value] : rule.values) wanted[name] = value;
            continue;
        }
        InstanceHandle at = handle;
        for (int i = 0; i < rule.up; i++) at = g_tree.contains(at) ? g_tree[at].parent : 0;
        const auto it = g_tree.find(at);
        if (it == g_tree.end()) continue;
        for (const auto& [name, value] : rule.values) it->second.given[name] = value;
        raised.push_back(at);
    }
    if (const auto it = g_tree.find(handle); it != g_tree.end())
        for (const auto& [name, value] : it->second.given) wanted[name] = value;
    return wanted;
}

struct Property {
    unsigned index = 0;
    std::wstring type;
    bool local = false, found = false;
};

Property FindProperty(InstanceHandle handle, const std::wstring& name) {
    Property found;
    unsigned sources = 0, count = 0;
    PropertyChainSource* source = nullptr;
    PropertyChainValue* value = nullptr;
    if (FAILED(g_service->GetPropertyValuesChain(handle, &sources, &source, &count, &value))) return found;
    for (unsigned i = 0; i < count; i++) {
        PropertyChainValue& v = value[i];
        if (v.PropertyName && name == v.PropertyName) {
            if (!found.found) found = { v.Index, v.Type ? v.Type : L"", false, true };
            if (v.PropertyChainIndex < sources && source[v.PropertyChainIndex].Source == BaseValueSourceLocal) found.local = true;
        }
        for (BSTR s : { v.Type, v.DeclaringType, v.ValueType, v.ItemType, v.Value, v.PropertyName }) SysFreeString(s);
    }
    for (unsigned i = 0; i < sources; i++) {
        PropertyChainSource& s = source[i];
        for (BSTR t : { s.TargetType, s.Name, s.SrcInfo.FileName, s.SrcInfo.Hash }) SysFreeString(t);
    }
    CoTaskMemFree(source);
    CoTaskMemFree(value);
    return found;
}

HRESULT Create(const std::wstring& type, const std::wstring& value, InstanceHandle& made) {
    Bstr t(type), v(value);
    return g_service->CreateInstance(t.s, value.empty() ? nullptr : v.s, &made);
}

// Создаёт кисть из разметки XAML. Заголовок с этим интерфейсом есть только в Windows SDK, поэтому описываем его сами.
MIDL_INTERFACE("9891c6bd-534f-4955-b85a-8a8dc0dca602")
IXamlReaderStatics : public IInspectable {
    virtual HRESULT STDMETHODCALLTYPE Load(HSTRING xaml, IInspectable** result) = 0;
};
// Фон у Border и у панелей (Grid, StackPanel). Описаны только нужные функции, порядок важен.
struct IBorder : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrush(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderBrush(IInspectable*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThickness(void*) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_BorderThickness(RECT) = 0;  // Thickness не вызываем, важно только место в таблице
    virtual HRESULT STDMETHODCALLTYPE get_Background(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Background(IInspectable*) = 0;
};
struct IPanel : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Children(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Background(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_Background(IInspectable*) = 0;
};
struct IBorderStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BorderBrushProperty(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BorderThicknessProperty(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundProperty(IInspectable**) = 0;
};
struct IPanelStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_BackgroundProperty(IInspectable**) = 0;
};
struct IPropertyChanged : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(IInspectable* sender, IInspectable* property) = 0;
};
struct IDependencyObject2 : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RegisterPropertyChangedCallback(IInspectable* property, IPropertyChanged* callback, INT64* token) = 0;
    virtual HRESULT STDMETHODCALLTYPE UnregisterPropertyChangedCallback(IInspectable* property, INT64 token) = 0;
};
constexpr GUID kBorder = { 0x797c4539, 0x45bd, 0x4633, { 0xa0, 0x44, 0xbf, 0xb0, 0x2e, 0xf5, 0x17, 0x0f } };
constexpr GUID kPanel = { 0xa50a4bbd, 0x8361, 0x469c, { 0x90, 0xda, 0xe9, 0xa4, 0x0c, 0x74, 0x74, 0xdf } };
constexpr GUID kBorderStatics = { 0xb81d1639, 0xe911, 0x4fd7, { 0xa4, 0xc4, 0xb9, 0xc7, 0xf0, 0x08, 0xb7, 0xfc } };
constexpr GUID kPanelStatics = { 0xf23d6b5d, 0x8330, 0x47a6, { 0xa0, 0x46, 0x25, 0xf5, 0x09, 0xb2, 0x52, 0x32 } };
constexpr GUID kPropertyChanged = { 0x45883d16, 0x27bf, 0x4bc1, { 0xac, 0x26, 0x94, 0xc1, 0x60, 0x1f, 0x3a, 0x49 } };
constexpr GUID kDependencyObject2 = { 0x29fed85d, 0x3d22, 0x43a1, { 0xad, 0xd0, 0x17, 0x02, 0x7c, 0x08, 0xb2, 0x12 } };
constexpr GUID kXamlReader = { 0x9891c6bd, 0x534f, 0x4955, { 0xb8, 0x5a, 0x8a, 0x8d, 0xc0, 0xdc, 0xa6, 0x02 } };

// Строка WinRT. Функции берём из combase.dll на ходу, чтобы не требовать лишних библиотек при сборке.
struct Hstring {
    HSTRING s = nullptr;
    explicit Hstring(std::wstring_view text) {
        static const auto make = Function<HRESULT(WINAPI*)(PCWSTR, UINT32, HSTRING*)>("WindowsCreateString");
        if (make) make(text.data(), static_cast<UINT32>(text.size()), &s);
    }
    ~Hstring() {
        static const auto drop = Function<HRESULT(WINAPI*)(HSTRING)>("WindowsDeleteString");
        if (drop) drop(s);
    }
    template <class F>
    static F Function(const char* name) {
        return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"combase.dll"), name)));
    }
};

template <class T>
HRESULT Statics(std::wstring_view type, const GUID& id, Ptr<T>& out) {
    static const auto get = Hstring::Function<HRESULT(WINAPI*)(HSTRING, REFIID, void**)>("RoGetActivationFactory");
    return get ? get(Hstring(type).s, id, reinterpret_cast<void**>(&out.p)) : E_NOTIMPL;
}

HRESULT LoadXaml(std::wstring xaml, InstanceHandle& made) {
    // Пространство имён дописываем сами, чтобы правила были короче.
    if (xaml.find(L"xmlns=") == std::wstring::npos)
        xaml.insert(xaml.find_first_of(L" />", 1), L" xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"");
    Ptr<IXamlReaderStatics> reader;
    Ptr<IInspectable> object;
    HRESULT hr = Statics(L"Windows.UI.Xaml.Markup.XamlReader", kXamlReader, reader);
    if (SUCCEEDED(hr)) hr = reader->Load(Hstring(xaml).s, &object.p);
    return SUCCEEDED(hr) ? g_diagnostics->GetHandleFromIInspectable(object.p, &made) : hr;
}

// #цвет, acrylic(#цвет, плотность, #цвет без эффектов), gradient(#цвет, #цвет, …) или готовая разметка <…Brush … />.
HRESULT MakeBrush(const std::wstring& text, InstanceHandle& made) {
    if (text.starts_with(L"<")) return LoadXaml(text, made);
    const size_t open = text.find(L'(');
    if (open == std::wstring::npos) return LoadXaml(L"<SolidColorBrush Color=\"" + text + L"\"/>", made);
    const std::wstring kind = text.substr(0, open);
    const auto parts = Split(text.substr(open + 1, text.rfind(L')') - open - 1), L',');
    if (kind == L"acrylic") {
        const std::wstring opacity = parts.size() > 1 ? parts[1] : L"0.5";
        return LoadXaml(L"<AcrylicBrush TintColor=\"" + parts[0] + L"\" FallbackColor=\"" + (parts.size() > 2 ? parts[2] : parts[0]) + L"\" TintOpacity=\"" + opacity + L"\"/>", made);
    }
    if (kind != L"gradient" || parts.size() < 2) return E_INVALIDARG;
    std::wstring xaml = L"<LinearGradientBrush StartPoint=\"0,0\" EndPoint=\"1,0\">";
    for (size_t i = 0; i < parts.size(); i++)
        xaml += L"<GradientStop Color=\"" + parts[i] + L"\" Offset=\"" + std::to_wstring(static_cast<double>(i) / (parts.size() - 1)) + L"\"/>";
    return LoadXaml(xaml + L"</LinearGradientBrush>", made);
}

template <class Interface>
struct Object : Interface {
    std::atomic<ULONG> refs = 1;
    Object() { g_objects++; }
    virtual ~Object() { g_objects--; }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --refs;
        if (!left) delete this;
        return left;
    }
};

using Held = std::shared_ptr<IInspectable>;
Held Hold(IInspectable* taken) {
    return { taken, [](IInspectable* p) { if (p) p->Release(); } };
}

// Фон элемента. В меню «Пуск» и в уведомлениях Windows задаёт его «состоянием», которое сильнее обычного значения и
// возвращается при каждом открытии окна. Поэтому ставим фон так, как это сделала бы сама программа, и следим за сменой.
struct Fill {
    struct Changed final : Object<IPropertyChanged> {
        Fill* owner = nullptr;
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
            const bool ok = id == __uuidof(IUnknown) || id == kPropertyChanged || id == __uuidof(IAgileObject);
            *out = ok ? this : nullptr;
            if (ok) AddRef();
            return ok ? S_OK : E_NOINTERFACE;
        }
        HRESULT STDMETHODCALLTYPE Invoke(IInspectable*, IInspectable*) override {
            if (!owner || owner->busy) return S_OK;
            owner->before = owner->Get();  // это новое значение самой Windows, его потом и вернём
            owner->Put(owner->ours.get());
            return S_OK;
        }
    };
    Ptr<IBorder> border;
    Ptr<IPanel> panel;
    Ptr<IDependencyObject2> element;
    Ptr<IInspectable> property;
    Held before, ours;
    Changed* callback = nullptr;
    INT64 token = 0;
    bool busy = false;

    // Пусто, если это не Border и не панель.
    static std::shared_ptr<Fill> Of(InstanceHandle handle) {
        IInspectable* raw = nullptr;
        if (FAILED(g_diagnostics->GetIInspectableFromHandle(handle, &raw)) || !raw) return {};
        const Held object = Hold(raw);
        auto fill = std::make_shared<Fill>();
        if (SUCCEEDED(raw->QueryInterface(kBorder, reinterpret_cast<void**>(&fill->border.p)))) {
            Ptr<IBorderStatics> statics;
            if (SUCCEEDED(Statics(L"Windows.UI.Xaml.Controls.Border", kBorderStatics, statics))) statics->get_BackgroundProperty(&fill->property.p);
        } else if (SUCCEEDED(raw->QueryInterface(kPanel, reinterpret_cast<void**>(&fill->panel.p)))) {
            Ptr<IPanelStatics> statics;
            if (SUCCEEDED(Statics(L"Windows.UI.Xaml.Controls.Panel", kPanelStatics, statics))) statics->get_BackgroundProperty(&fill->property.p);
        } else {
            return {};
        }
        fill->before = fill->Get();
        if (fill->property.p && SUCCEEDED(raw->QueryInterface(kDependencyObject2, reinterpret_cast<void**>(&fill->element.p)))) {
            fill->callback = new Changed;
            fill->callback->owner = fill.get();
            fill->element->RegisterPropertyChangedCallback(fill->property.p, fill->callback, &fill->token);
        }
        return fill;
    }
    Held Get() const {
        IInspectable* value = nullptr;
        border.p ? border->get_Background(&value) : panel->get_Background(&value);
        return Hold(value);
    }
    HRESULT Put(IInspectable* value) {
        busy = true;
        const HRESULT hr = border.p ? border->put_Background(value) : panel->put_Background(value);
        busy = false;
        return hr;
    }
    ~Fill() {
        if (!callback) return;
        callback->owner = nullptr;
        if (token) element->UnregisterPropertyChangedCallback(property.p, token);
        callback->Release();
    }
};

std::shared_ptr<IInspectable> CurrentValue(InstanceHandle handle, unsigned index) {
    InstanceHandle value = 0;
    IInspectable* object = nullptr;
    if (FAILED(g_service->GetProperty(handle, index, &value)) || !value || FAILED(g_diagnostics->GetIInspectableFromHandle(value, &object))) return {};
    return { object, [](IInspectable* p) { if (p) p->Release(); } };
}

HRESULT Restore(InstanceHandle handle, const Saved& s) {
    if (s.fill) {
        const HRESULT hr = s.fill->Put(s.fill->before.get());
        return s.local ? hr : g_service->ClearProperty(handle, s.index);
    }
    InstanceHandle value = 0;
    if (!s.local || !s.before || FAILED(g_diagnostics->GetHandleFromIInspectable(s.before.get(), &value))) return g_service->ClearProperty(handle, s.index);
    return g_service->SetProperty(handle, value, s.index);
}

// Приводит один элемент к правилам. Работает в том потоке, где живёт элемент, и не держит g_lock во время вызовов XAML.
void Dress(InstanceHandle handle) {
    std::map<std::wstring, std::wstring> wanted;
    std::map<std::wstring, Saved> saved;
    std::vector<InstanceHandle> raised;
    std::wstring who;
    {
        std::lock_guard lock(g_lock);
        wanted = Wanted(handle, raised);
        const Element& e = g_tree[handle];
        saved = e.saved;
        who = e.type + L"#" + e.name;
    }
    for (const InstanceHandle up : raised) Dress(up);
    if (wanted.empty() && saved.empty()) return;
    for (auto it = saved.begin(); it != saved.end();) {
        if (wanted.contains(it->first)) {
            ++it;
            continue;
        }
        if (const HRESULT hr = Restore(handle, it->second); FAILED(hr)) Log(who + L": не вернулось " + it->first + L", " + Code(hr));
        it = saved.erase(it);
    }
    for (const auto& [name, value] : wanted) {
        const auto old = saved.find(name);
        if (old != saved.end() && old->second.now == value && !g_force) continue;
        const Property p = FindProperty(handle, name);
        if (!p.found) {
            Log(who + L": нет свойства " + name);
            g_failed++;
            continue;
        }
        InstanceHandle made = 0;
        HRESULT hr = p.type.ends_with(L".Brush") ? MakeBrush(value, made) : Create(p.type, value, made);
        Saved s = old == saved.end() ? Saved{ p.index, p.local, p.local ? CurrentValue(handle, p.index) : nullptr, L"" } : old->second;
        if (name == L"Background" && !s.fill) s.fill = Fill::Of(handle);
        IInspectable* brush = nullptr;
        if (SUCCEEDED(hr) && s.fill && SUCCEEDED(g_diagnostics->GetIInspectableFromHandle(made, &brush))) {
            s.fill->ours = Hold(brush);
            hr = s.fill->Put(brush);
        } else if (SUCCEEDED(hr)) {
            hr = g_service->SetProperty(handle, made, p.index);
        }
        if (FAILED(hr)) {
            Log(who + L": " + name + L" = " + value + L" (" + p.type + L") не подошло, " + Code(hr));
            g_failed++;
            continue;
        }
        s.now = value;
        saved[name] = s;
        g_changed++;
    }
    std::lock_guard lock(g_lock);
    if (const auto it = g_tree.find(handle); it != g_tree.end()) it->second.saved.swap(saved);  // прежние значения освободятся уже без замка
}

struct Watcher final : Object<IVisualTreeServiceCallback2> {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        const bool ok = id == __uuidof(IUnknown) || id == __uuidof(IVisualTreeServiceCallback) || id == __uuidof(IVisualTreeServiceCallback2) ||
                        id == __uuidof(IAgileObject);
        *out = ok ? this : nullptr;
        if (ok) AddRef();
        return ok ? S_OK : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE OnVisualTreeChange(ParentChildRelation relation, VisualElement element, VisualMutationType change) override {
        if (change == Remove) {
            Element gone;  // освобождаем уже без замка: деструкторы вызывают XAML
            std::lock_guard lock(g_lock);
            if (const auto it = g_tree.find(element.Handle); it != g_tree.end()) {
                gone = std::move(it->second);
                g_tree.erase(it);
            }
            return S_OK;
        }
        g_seen++;
        Element other;
        {
            std::lock_guard lock(g_lock);
            Element& e = g_tree[element.Handle];
            const std::wstring type = element.Type ? element.Type : L"";
            if (e.type != type) other = std::exchange(e, {});  // по этому адресу уже другой элемент
            e.type = type;
            e.name = element.Name ? element.Name : L"";
            e.parent = relation.Parent;
            e.given.clear();
        }
        Dress(element.Handle);
        return S_OK;  // после ошибки Windows перестала бы сообщать об изменениях
    }
    HRESULT STDMETHODCALLTYPE OnElementStateChanged(InstanceHandle, VisualElementState, LPCWSTR) override { return S_OK; }
};

// При подписке Windows заодно включает диагностику композиции. Нам она не нужна, а в программе с несколькими
// потоками окон, как Проводник, портит память. Выключается она параметром реестра DisableCompositionDiag, который
// читается один раз во время подписки. Чтобы не трогать реестр, отвечаем на это одно чтение сами: на время подписки
// подменяем две ссылки в таблице импорта Windows.UI.Xaml.dll и сразу возвращаем их обратно.
namespace quiet {
thread_local bool t_on;

LSTATUS WINAPI Open(HKEY key, LPCWSTR path, DWORD options, REGSAM access, PHKEY out) {
    const LSTATUS result = RegOpenKeyExW(key, path, options, access, out);
    if (result == ERROR_SUCCESS || !t_on || !path || _wcsicmp(path, L"Software\\Microsoft\\XAML\\Debug") != 0) return result;
    return RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft", options, access, out);
}

LSTATUS WINAPI Query(HKEY key, LPCWSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size) {
    if (!t_on || !name || _wcsicmp(name, L"DisableCompositionDiag") != 0) return RegQueryValueExW(key, name, reserved, type, data, size);
    if (type) *type = REG_DWORD;
    if (data && size && *size >= sizeof(DWORD)) *reinterpret_cast<DWORD*>(data) = 1;
    if (size) *size = sizeof(DWORD);
    return ERROR_SUCCESS;
}

void** FindImport(const char* name) {
    auto* base = reinterpret_cast<BYTE*>(GetModuleHandleW(L"Windows.UI.Xaml.dll"));
    if (!base) return nullptr;
    const auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD rva = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress;
    if (!rva) return nullptr;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + rva); d->Name; d++) {
        if (!d->OriginalFirstThunk) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, slots++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData)->Name, name) == 0)
                return reinterpret_cast<void**>(&slots->u1.Function);
        }
    }
    return nullptr;
}

void* Swap(void** slot, void* to) {
    DWORD old = 0;
    if (!slot || !VirtualProtect(slot, sizeof *slot, PAGE_READWRITE, &old)) return nullptr;
    void* before = InterlockedExchangePointer(slot, to);
    VirtualProtect(slot, sizeof *slot, old, &old);
    return before;
}

struct Scope {
    void **open = FindImport("RegOpenKeyExW"), **query = FindImport("RegQueryValueExW");
    void *wasOpen = nullptr, *wasQuery = nullptr;
    Scope() {
        t_on = open && query;
        if (!t_on) return;
        wasOpen = Swap(open, reinterpret_cast<void*>(&Open));
        wasQuery = Swap(query, reinterpret_cast<void*>(&Query));
    }
    ~Scope() {
        if (wasOpen) Swap(open, wasOpen);
        if (wasQuery) Swap(query, wasQuery);
        t_on = false;
    }
};
}  // namespace quiet

// При подписке Windows заново перечисляет все элементы, каждый в его потоке. Этим и пользуемся, чтобы сменить стиль.
bool Apply(Watcher* watcher, const std::wstring& style, bool force = false) {
    g_force = force;
    static bool advised = false;
    auto rules = ParseRules(style);
    HRESULT hr = S_OK;
    // Второй проход нужен, только если после первого выяснилось, что раскладка панели другая.
    for (int pass = 0; pass < 2; pass++) {
        if (advised) g_service->UnadviseVisualTreeChange(watcher);
        {
            std::lock_guard lock(g_lock);
            g_rules = rules;
            for (const Rule& rule : g_rules)
                if (!rule.condition.empty() && !g_conditions.contains(rule.condition)) g_conditions[rule.condition].path = ParsePath(rule.condition);
            for (auto& [text, c] : g_conditions) c.seen = false;
        }
        g_seen = g_changed = g_failed = 0;
        {
            quiet::Scope quiet;
            static bool told = false;
            if (!quiet::t_on && !std::exchange(told, true)) Log(L"Диагностику композиции выключить не удалось");
            hr = g_service->AdviseVisualTreeChange(watcher);
        }
        advised = SUCCEEDED(hr);
        bool again = false;
        std::lock_guard lock(g_lock);
        for (auto& [text, c] : g_conditions) again |= std::exchange(c.known, c.seen) != c.seen;
        if (!again) break;
    }
    ResetEvent(g_link[kApply]);
    g_force = false;
    wchar_t text[160];
    swprintf(text, 160, L"Элементов %d, изменено %d, ошибок %d, код %08lX", g_seen.load(), g_changed.load(), g_failed.load(),
             static_cast<unsigned long>(hr));
    Log(text);
    return advised;
}

DWORD WINAPI Main(void*) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    auto* watcher = new Watcher;
    const auto style = [] { return std::wstring(g_channel->style, wcsnlen(g_channel->style, std::size(g_channel->style))); };
    Apply(watcher, style());
    SetEvent(g_link[kReady]);
    HANDLE events[] = { g_link[kStop], g_link[kOwner], g_link[kApply] };  // если настройщик пропал, тоже возвращаем всё как было
    // Через секунду после смены стиля выставляем всё ещё раз: Windows могла по-своему расставить то, что изменило размер.
    bool settle = true;
    for (;;) {
        const DWORD what = WaitForMultipleObjects(3, events, FALSE, settle ? 1000 : INFINITE);
        if (what != WAIT_OBJECT_0 + 2 && what != WAIT_TIMEOUT) break;
        settle = what != WAIT_TIMEOUT;
        Apply(watcher, style(), !settle);
    }
    Apply(watcher, L"");
    g_service->UnadviseVisualTreeChange(watcher);
    g_service.Reset();
    g_diagnostics.Reset();
    watcher->Release();
    // Выгружаемся, только если Windows больше не держит наши объекты. Иначе остаёмся в памяти: это безвредно.
    for (int i = 0; i < 30 && g_objects > 0; i++) Sleep(100);
    const bool free = g_objects == 0;
    Log(free ? L"Всё как было, помощник выгружен" : L"Всё как было, помощник остался в памяти");
    if (SUCCEEDED(com)) CoUninitialize();
    Sleep(300);
    SetEvent(g_link[kGone]);
    {
        std::lock_guard lock(g_lock);
        g_tree.clear();
        g_rules.clear();
        g_conditions.clear();
    }
    UnmapViewOfFile(g_channel);
    for (HANDLE h : g_link) CloseHandle(h);
    if (free) FreeLibraryAndExitThread(ThisModule(), 0);
    return 0;
}

struct Tap final : Object<IObjectWithSite> {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        const bool ok = id == __uuidof(IUnknown) || id == __uuidof(IObjectWithSite);
        *out = ok ? this : nullptr;
        if (ok) AddRef();
        return ok ? S_OK : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE SetSite(IUnknown* site) override {
        if (!site || g_service.p) return S_OK;
        if (FAILED(site->QueryInterface(__uuidof(IXamlDiagnostics), reinterpret_cast<void**>(&g_diagnostics.p)))) return E_FAIL;
        // Настройщик передаёт номера объектов, которые он уже открыл для этого процесса.
        BSTR data = nullptr;
        g_diagnostics->GetInitializationData(&data);
        const auto numbers = Split(data ? data : L"", L' ');
        SysFreeString(data);
        if (numbers.size() == kLinks) {
            for (int i = 0; i < kLinks; i++) g_link[i] = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(wcstoull(numbers[i].c_str(), nullptr, 16)));
            g_channel = static_cast<Channel*>(MapViewOfFile(g_link[kSection], FILE_MAP_ALL_ACCESS, 0, 0, 0));
        }
        if (!g_channel || FAILED(site->QueryInterface(__uuidof(IVisualTreeService3), reinterpret_cast<void**>(&g_service.p)))) {
            g_diagnostics.Reset();
            return E_FAIL;
        }
        // Подписываться прямо отсюда нельзя: вызов ждёт этот же поток.
        if (HANDLE thread = CreateThread(nullptr, 0, Main, nullptr, 0, nullptr)) CloseHandle(thread);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSite(REFIID, void** out) override {
        *out = nullptr;
        return E_FAIL;
    }
};

struct Factory final : Object<IClassFactory> {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        const bool ok = id == __uuidof(IUnknown) || id == __uuidof(IClassFactory);
        *out = ok ? this : nullptr;
        if (ok) AddRef();
        return ok ? S_OK : E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID id, void** out) override {
        *out = nullptr;
        if (outer) return CLASS_E_NOAGGREGATION;
        auto* tap = new Tap;
        const HRESULT hr = tap->QueryInterface(id, out);
        tap->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL) override { return S_OK; }
};

}  // namespace agent

// ================================================================ Настройщик

bool English() {
    static const bool english = [] {
        wchar_t lang[8];
        return GetEnvironmentVariableW(L"COLERT_LANG", lang, 8) && wcscmp(lang, L"en") == 0;
    }();
    return english;
}
const wchar_t* T(const wchar_t* ru, const wchar_t* en) { return English() ? en : ru; }

enum Background { kNative, kClear, kSolid, kAcrylic, kGradient, kGlass, kGlow };
enum Tone { kOwn, kWallpaper, kDaytime };

struct Options {
    int background = kGlass, tone = kOwn, color = 0x323232, density = 15, radius = 15, border = 0, menus = 1;
    // Дальше у каждого плагина своё, лишнее остаётся нулём.
    int island = 0, side = 0, round = 0, text = 0, noLine = 0, accent = 0, noDate = 0, noChevron = 0, noLanguage = 0, noCorner = 0;
    int hideA = 0, hideB = 0, hideC = 0, hideD = 0;
};

struct Field {
    const wchar_t* name;
    int Options::*value;
    int max;
};
constexpr Field kFields[] = {
    { L"background", &Options::background, 6 }, { L"tone", &Options::tone, 2 },           { L"color", &Options::color, 0xFFFFFF },
    { L"density", &Options::density, 100 },     { L"radius", &Options::radius, 30 },      { L"border", &Options::border, 1 },
    { L"menus", &Options::menus, 1 },           { L"island", &Options::island, 1 },       { L"side", &Options::side, 600 },
    { L"round", &Options::round, 1 },           { L"text", &Options::text, 2 },           { L"noLine", &Options::noLine, 1 },
    { L"accent", &Options::accent, 1 },         { L"noDate", &Options::noDate, 1 },       { L"noChevron", &Options::noChevron, 1 },
    { L"noLanguage", &Options::noLanguage, 1 }, { L"noCorner", &Options::noCorner, 1 },   { L"hideA", &Options::hideA, 1 },
    { L"hideB", &Options::hideB, 1 },           { L"hideC", &Options::hideC, 1 },         { L"hideD", &Options::hideD, 1 },
};

struct Preset {
    const wchar_t *ru, *en;
    Options options;
};
constexpr int kSwatches[] = { 0x323232, 0x1F5B3F, 0x1D4E89, 0x5B3FA0, 0xD2566E, 0xC7772E, 0xE8E6DF };

HWND g_window;
const Options& FirstOptions();
Options g_options = FirstOptions();
int g_tone = 0;  // цвет, который получился с учётом обоев и времени
std::wstring g_status;
bool g_bad = false;
std::thread& g_ui = *new std::thread;
HANDLE g_quit;
std::wstring g_copy;  // библиотека, которую загружает Windows
FILETIME g_rulesTime{};
constexpr UINT WM_OPEN = WM_APP + 1, WM_STATUS = WM_APP + 2;

std::wstring File(const wchar_t* name) { return ColertDataDir() + L"\\" + name; }

void LoadOptions() {
    for (const Field& f : kFields) {
        const int v = static_cast<int>(GetPrivateProfileIntW(L"style", f.name, g_options.*f.value, File(L"style.ini").c_str()));
        g_options.*f.value = std::clamp(v, 0, f.max);
    }
}

void SaveOptions() {
    std::string text = "[style]\r\n";
    for (const Field& f : kFields) text += Narrow(f.name) + "=" + std::to_string(g_options.*f.value) + "\r\n";
    WriteAll(File(L"style.ini"), text);
}

// ---------------------------------------------------------------- Цвет

int Mix(int a, int b, double t) {
    int out = 0;
    for (int shift : { 16, 8, 0 }) {
        const int x = (a >> shift) & 255, y = (b >> shift) & 255;
        out |= static_cast<int>(x + (y - x) * t + 0.5) << shift;
    }
    return out;
}

COLORREF Ref(int rgb) { return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }

double Light(int rgb) { return (0.299 * ((rgb >> 16) & 255) + 0.587 * ((rgb >> 8) & 255) + 0.114 * (rgb & 255)) / 255; }

std::wstring Hex(int rgb, double alpha = 1) {
    wchar_t text[16];
    swprintf(text, 16, L"#%02X%06X", static_cast<int>(alpha * 255 + 0.5), rgb);
    return text;
}

// Главный цвет обоев: яркие точки весят больше, чем серые.
int WallpaperColor() {
    static std::wstring lastPath;
    static FILETIME lastTime{};
    static int last = 0x2A3037;
    wchar_t path[MAX_PATH] = L"";
    SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
    WIN32_FILE_ATTRIBUTE_DATA info{};
    if (!path[0] || !GetFileAttributesExW(path, GetFileExInfoStandard, &info)) {
        const COLORREF c = GetSysColor(COLOR_DESKTOP);
        return GetRValue(c) << 16 | GetGValue(c) << 8 | GetBValue(c);
    }
    if (lastPath == path && CompareFileTime(&lastTime, &info.ftLastWriteTime) == 0) return last;
    agent::Ptr<IWICImagingFactory> wic;
    agent::Ptr<IWICBitmapDecoder> decoder;
    agent::Ptr<IWICBitmapFrameDecode> frame;
    agent::Ptr<IWICBitmapScaler> scaler;
    agent::Ptr<IWICFormatConverter> pixels;
    constexpr UINT side = 48;
    std::vector<BYTE> data(side * side * 4);
    const bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), reinterpret_cast<void**>(&wic.p))) &&
                    SUCCEEDED(wic->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder.p)) &&
                    SUCCEEDED(decoder->GetFrame(0, &frame.p)) && SUCCEEDED(wic->CreateBitmapScaler(&scaler.p)) &&
                    SUCCEEDED(scaler->Initialize(frame.p, side, side, WICBitmapInterpolationModeFant)) && SUCCEEDED(wic->CreateFormatConverter(&pixels.p)) &&
                    SUCCEEDED(pixels->Initialize(scaler.p, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
                    SUCCEEDED(pixels->CopyPixels(nullptr, side * 4, static_cast<UINT>(data.size()), data.data()));
    if (!ok) return last;
    double sum[3]{}, weight = 0;
    for (size_t i = 0; i < data.size(); i += 4) {
        const int b = data[i], g = data[i + 1], r = data[i + 2], high = std::max({ r, g, b }), low = std::min({ r, g, b });
        const double w = 4 + (high - low) * (high / 255.0);
        sum[0] += r * w, sum[1] += g * w, sum[2] += b * w, weight += w;
    }
    last = static_cast<int>(sum[0] / weight) << 16 | static_cast<int>(sum[1] / weight) << 8 | static_cast<int>(sum[2] / weight);
    lastPath = path;
    lastTime = info.ftLastWriteTime;
    return last;
}

int DaytimeColor() {
    constexpr struct {
        double hour;
        int color;
    } day[] = { { 0, 0x141B33 }, { 5, 0x24264A }, { 7.5, 0xD98263 }, { 10, 0x5B9BD0 }, { 16, 0x3F86C6 }, { 19.5, 0xB8567A }, { 22, 0x2B2550 }, { 24, 0x141B33 } };
    SYSTEMTIME now;
    GetLocalTime(&now);
    const double hour = now.wHour + now.wMinute / 60.0;
    for (size_t i = 1; i < std::size(day); i++)
        if (hour <= day[i].hour) return Mix(day[i - 1].color, day[i].color, (hour - day[i - 1].hour) / (day[i].hour - day[i - 1].hour));
    return day[0].color;
}

int CurrentTone() { return g_options.tone == kWallpaper ? WallpaperColor() : g_options.tone == kDaytime ? DaytimeColor() : g_options.color; }

// Второй цвет градиента: сосед по цветовому кругу, как на закатном небе.
int Partner(int color) {
    const double r = ((color >> 16) & 255) / 255.0, g = ((color >> 8) & 255) / 255.0, b = (color & 255) / 255.0;
    const double high = std::max({ r, g, b }), range = high - std::min({ r, g, b });
    double hue = range == 0 ? 210 : high == r ? 60 * (g - b) / range : high == g ? 120 + 60 * (b - r) / range : 240 + 60 * (r - g) / range;
    const double vivid = high == 0 ? 0 : range / high;
    hue = std::fmod(hue + 45 + 360, 360.0);
    const auto part = [&](int n) {
        const double k = std::fmod(n + hue / 60, 6.0);
        return static_cast<int>((high - high * vivid * std::max(0.0, std::min({ k, 4 - k, 1.0 }))) * 255 + 0.5);
    };
    return part(5) << 16 | part(3) << 8 | part(1);
}

// ---------------------------------------------------------------- Правила

std::wstring Num(double v) {
    wchar_t text[16];
    swprintf(text, 16, L"%.2f", v);
    return text;
}

// Кисть фона по настройкам. Размытие рисует сама Windows. Если в ней выключены эффекты прозрачности, вместо него будет цвет.
std::wstring Brush() {
    const Options& o = g_options;
    const double d = o.density / 100.0;
    const auto acrylic = [&](double tint, double luminosity, double without) {
        return L"<AcrylicBrush TintColor=\"" + Hex(g_tone) + L"\" TintOpacity=\"" + Num(tint) + L"\"" +
               (luminosity < 0 ? L"" : L" TintLuminosityOpacity=\"" + Num(luminosity) + L"\"") + L" FallbackColor=\"" + Hex(g_tone, without) + L"\"/>";
    };
    switch (o.background) {
        case kSolid: return Hex(g_tone, d);
        case kAcrylic: return acrylic(d, -1, 0.4 + 0.6 * d);
        case kGradient: return L"gradient(" + Hex(g_tone, d) + L", " + Hex(Partner(g_tone), d) + L")";
        case kGlass: return acrylic(d, 0, 0.35 + 0.65 * d);
        case kGlow: return acrylic(0, d, 0.5 + 0.5 * d);
        default: return L"Transparent";
    }
}

// Тонкая светлая рамка, как у стекла.
const wchar_t* Edge() {
    return L"<LinearGradientBrush StartPoint=\"0,0\" EndPoint=\"0,1\"><GradientStop Color=\"#60A0A0A0\" Offset=\"0\"/>"
           L"<GradientStop Color=\"#38606060\" Offset=\"0.3\"/><GradientStop Color=\"#58909090\" Offset=\"1\"/></LinearGradientBrush>";
}

// Свойства подложки: фон, рамка, углы.
std::wstring Plate(int radius) {
    std::wstring s = g_options.background == kNative ? L"" : L"  Background = " + Brush() + L"\n";
    s += L"  CornerRadius = " + std::to_wstring(radius) + L"\n";
    if (g_options.border) return s + L"  BorderThickness = 1\n  BorderBrush = " + Edge() + L"\n";
    return g_options.background == kNative ? s : s + L"  BorderThickness = 0\n";
}

std::wstring Hide(int on, const wchar_t* what) { return on ? std::wstring(what) + L"\n  Visibility = Collapsed\n" : std::wstring(); }

// ---------------------------------------------------------------- Окно: общие части

enum class Look { Preset, Choice, Swatch, Slider, Check, Button };
struct Widget {
    Look look;
    RECT box;  // при 96 dpi
    std::wstring text;
    std::function<bool()> on;
    std::function<void(int)> act;  // для ползунка новое значение, для остальных ноль
    int data = 0;
    int Options::*field = nullptr;  // только у ползунка, data тогда наибольшее значение
};
struct Title {
    int x, y;
    const wchar_t* text;
};
std::vector<Widget> g_widgets;
std::vector<Title> g_titles;
void Changed();

Widget& Add(Look look, int x, int y, int w, int h, const wchar_t* text, std::function<bool()> on, std::function<void(int)> act, int data = 0) {
    return g_widgets.emplace_back(Widget{ look, { x, y, x + w, y + h }, text, std::move(on), std::move(act), data });
}
void Choice(int x, int y, int w, int Options::*field, int value, const wchar_t* text) {
    Add(Look::Choice, x, y, w, 34, text, [=] { return g_options.*field == value; }, [=](int) { g_options.*field = value; Changed(); });
}
void Check(int x, int y, int Options::*field, const wchar_t* text) {
    Add(Look::Check, x, y, 344, 26, text, [=] { return g_options.*field != 0; }, [=](int) { g_options.*field = !(g_options.*field); Changed(); });
}
// У процентов единица «%», у размеров её нет.
void Slider(int y, int Options::*field, int most, const wchar_t* title, const wchar_t* unit) {
    g_titles.push_back({ 392, y + 3, title });
    Add(Look::Slider, 510, y, 180, 26, unit, nullptr, [=](int v) { if (g_options.*field != v) { g_options.*field = v; Changed(); } }, most).field = field;
}

int S(int v);
void Round(HDC dc, const RECT& r, COLORREF fill, COLORREF line, int radius = 12);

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
    constexpr int gap = 4;
    const std::wstring m = std::to_wstring(g_options.side), g = std::to_wstring(gap), z = L",";
    const std::wstring moved = L"  Margin = " + m + z + g + L",-" + m + z + g + L"\n", repeater = L"ItemsRepeater#TaskbarFrameRepeater > ";
    return L"! Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n"
           L"Taskbar.TaskbarFrame\n  Width = NaN\n  HorizontalAlignment = Stretch\n  Margin = " + m + L",0," + m + L",0\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid\n  Margin = 0," + g + L",0," + g + L"\n"
           L"SystemTray.SystemTrayFrame\n  Margin = 0," + g + z + m + z + g + L"\n  Height = NaN\n  VerticalAlignment = Stretch\n"
           L"? Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid\n  Margin = " + m + z + g + z + m + z + g + L"\n"
           L"Taskbar.TaskbarFrame > Grid#RootGrid > ItemsRepeater#TaskbarFrameRepeater\n  Margin = 0,0," + std::to_wstring(2 * g_options.side) + L",0\n" +
           repeater + L"Taskbar.ExperienceToggleButton, " + repeater + L"Taskbar.TaskListButton, " + repeater + L"Taskbar.OverflowToggleButton, " +
           repeater + L"Taskbar.AugmentedEntryPointButton\n" + moved +
           L"Taskbar.TaskbarExtensionElement\n  Margin = " + m + L",0,-" + m + L",0\n"
           L"Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame ^2\n  Margin = " + std::to_wstring(g_options.side + 58) + L",0,-" +
           std::to_wstring(2 * g_options.side) + L",0\n  HorizontalAlignment = Right\n"
           L"Taskbar.TaskbarExtensionElement > ContentPresenter > SystemTray.SystemTrayFrame\n  Margin = 0," + g + z + m + z + g + L"\n"
           L"*\n";
}

std::wstring PluginRules() {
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

const Options& FirstOptions() { return kPresets[0].options; }

std::wstring BuildRules() {
    g_tone = CurrentTone();
    return PluginRules() + L"*\n" + Wide(ReadAll(File(L"rules.txt")));
}

const wchar_t* RulesHelp() {
    return T(L"// Свои правила. Сохраните файл, и они применятся сразу.\n"
             L"// Строка без отступа: путь к элементу. Под ней с отступом: Свойство = значение.\n"
             L"// Названия элементов: " GUIDE L"\n"
             L"// Цвет: #AARRGGBB, acrylic(#FF203040, 0.5), <AcrylicBrush …/> или gradient(#FF203040, #FF804060).\n"
             L"// Состояния (со знаком @), переменные и [условия] из справочника не поддерживаются.\n//\n"
             L"// Пример, уберите // в начале двух строк:\n" EXAMPLE,
             L"// Your own rules. Save the file and they apply at once.\n"
             L"// A line without indent is the path to an element. Indented lines below it: Property = value.\n"
             L"// Element names: " GUIDE L"\n"
             L"// Colors: #AARRGGBB, acrylic(#FF203040, 0.5), <AcrylicBrush …/> or gradient(#FF203040, #FF804060).\n"
             L"// States (with @), variables and [conditions] from the guide are not supported.\n//\n"
             L"// Example, remove // from the two lines:\n" EXAMPLE);
}

void OpenRules() {
    const std::wstring path = File(L"rules.txt");
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) WriteAll(path, "\xEF\xBB\xBF" + Narrow(RulesHelp()));
    ShellExecuteW(nullptr, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}

bool RulesChanged() {
    WIN32_FILE_ATTRIBUTE_DATA info{};
    GetFileAttributesExW(File(L"rules.txt").c_str(), GetFileExInfoStandard, &info);
    const bool changed = CompareFileTime(&info.ftLastWriteTime, &g_rulesTime) != 0;
    g_rulesTime = info.ftLastWriteTime;
    return changed;
}

// ---------------------------------------------------------------- Связь с Windows

void Tell(const wchar_t* text, bool bad = false) {
    // Строки постоянные, поэтому указатель можно передать в поток окна.
    static const wchar_t* last = nullptr;
    if (std::exchange(last, text) == text) return;
    if (HWND w = g_window) PostMessageW(w, WM_STATUS, bad, reinterpret_cast<LPARAM>(text));
    ColertLog(L"%ls", text);
}

// Процесс Windows, который рисует часть экрана, и связь с помощником в нём.
struct Target {
    const wchar_t* name;
    DWORD pid = 0;
    bool on = false;
    int failures = 0;
    ULONGLONG next = 0;  // раньше этого времени не подключаемся
    HANDLE link[kLinks]{};
    Channel* channel = nullptr;
    LONG shown = 0;
};
std::vector<Target> g_targets;
std::mutex g_targetsLock;
std::wstring g_style;  // правила под тем же замком

void ShowLog(Target& t) {
    if (!t.channel) return;
    const LONG size = t.channel->logged;
    for (const std::wstring& line : Split(std::wstring(t.channel->log + t.shown, size - t.shown), L'\n'))
        if (!line.empty()) ColertLog(L"%ls: %ls", t.name, line.c_str());
    t.shown = size;
}

void Disconnect(Target& t) {
    ShowLog(t);
    if (t.channel) UnmapViewOfFile(std::exchange(t.channel, nullptr));
    for (HANDLE& h : t.link)
        if (h) CloseHandle(std::exchange(h, nullptr));
    t.on = false;
    t.shown = 0;
}

using Initialize = HRESULT(WINAPI*)(PCWSTR, DWORD, PCWSTR, PCWSTR, CLSID, PCWSTR);

HRESULT Inject(DWORD pid, const std::wstring& data) {
    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto start = xaml ? reinterpret_cast<Initialize>(reinterpret_cast<void*>(GetProcAddress(xaml, "InitializeXamlDiagnosticsEx"))) : nullptr;
    if (!start) return E_NOTIMPL;
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(ThisModule(), self, MAX_PATH * 2);
    HRESULT hr = E_FAIL;
    // Номер свободного подключения заранее неизвестен, поэтому перебираем.
    // Если окно ещё не построено, не найдётся ни одно: тогда лучше подождать и начать сначала.
    const ULONGLONG end = GetTickCount64() + 8000;
    for (int i = 1; i <= 500 && GetTickCount64() < end; i++) {
        hr = start((L"VisualDiagConnection" + std::to_wstring(i)).c_str(), pid, nullptr, self, kAgentClass, data.c_str());
        if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) break;
    }
    return hr;
}

// Подключение иногда зависает, если процесс ещё запускается. Поэтому подключаемся из отдельного процесса:
// тот же colert.exe с той же библиотекой, но с номером процесса в переменной.
constexpr wchar_t kTargetVariable[] = L"COLERT_STYLER_TARGET";

bool Connect(Target& t) {
    HANDLE process = OpenProcess(PROCESS_DUP_HANDLE, FALSE, t.pid);
    if (!process) {
        ColertLog(L"%ls: нет доступа, ошибка %lu", t.name, GetLastError());
        return false;
    }
    t.link[kSection] = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Channel), nullptr);
    for (int i : { kReady, kApply, kStop, kGone }) t.link[i] = CreateEventW(nullptr, i == kStop, FALSE, nullptr);
    DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &t.link[kOwner], SYNCHRONIZE, FALSE, 0);
    t.channel = static_cast<Channel*>(MapViewOfFile(t.link[kSection], FILE_MAP_ALL_ACCESS, 0, 0, 0));
    HANDLE remote[kLinks]{};
    std::wstring data;
    bool ok = t.channel != nullptr;
    for (int i = 0; i < kLinks && ok; i++) {
        ok = DuplicateHandle(GetCurrentProcess(), t.link[i], process, &remote[i], 0, FALSE, DUPLICATE_SAME_ACCESS);
        wchar_t number[24];
        swprintf(number, 24, L"%ls%llX", i ? L" " : L"", static_cast<unsigned long long>(reinterpret_cast<UINT_PTR>(remote[i])));
        data += number;
    }
    if (ok) {
        {
            std::lock_guard lock(g_targetsLock);
            wcsncpy(t.channel->style, g_style.c_str(), std::size(t.channel->style) - 1);
        }
        wchar_t exe[MAX_PATH * 2];
        GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
        std::wstring line = L"\"" + std::wstring(exe) + L"\" --run \"" + g_copy + L"\"";
        SetEnvironmentVariableW(kTargetVariable, (std::to_wstring(t.pid) + L" " + data).c_str());
        STARTUPINFOW si{ sizeof si };
        PROCESS_INFORMATION pi{};
        ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        SetEnvironmentVariableW(kTargetVariable, nullptr);
        if (ok) {
            HANDLE wait[] = { t.link[kReady], g_quit };
            ok = WaitForMultipleObjects(2, wait, FALSE, 12000) == WAIT_OBJECT_0;
            if (WaitForSingleObject(pi.hProcess, ok ? 2000 : 0) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
            DWORD code = 0;
            GetExitCodeProcess(pi.hProcess, &code);
            if (!ok) ColertLog(L"%ls не принял помощника: %08lX", t.name, code);
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
    if (!ok) {
        SetEvent(t.link[kStop]);  // вдруг помощник всё же загрузится позже
        Disconnect(t);
    }
    CloseHandle(process);
    return ok;
}

std::map<std::wstring, DWORD> FindProcesses() {
    std::map<std::wstring, DWORD> found;
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W p{ sizeof p };
    for (BOOL ok = Process32FirstW(list, &p); ok; ok = Process32NextW(list, &p)) {
        DWORD its = 0;
        for (const Target& t : g_targets)
            if (_wcsicmp(t.name, p.szExeFile) == 0 && ProcessIdToSessionId(p.th32ProcessID, &its) && its == session) found[t.name] = p.th32ProcessID;
    }
    CloseHandle(list);
    // Проводников бывает несколько, панель рисует только один.
    if (found.contains(L"explorer.exe")) {
        DWORD shell = 0;
        GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &shell);
        found[L"explorer.exe"] = shell;
    }
    return found;
}

// Windows усыпляет меню и центр уведомлений, пока они закрыты. Спящий процесс не ответит, ждём, когда его откроют.
bool Asleep(DWORD pid) {
    struct {
        SIZE_T size;
        PROCESS_BASIC_INFORMATION basic;
        ULONG flags;
    } info{ sizeof info };
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    const bool ok = NtQueryInformationProcess(process, ProcessBasicInformation, &info, sizeof info, nullptr) >= 0;
    CloseHandle(process);
    return ok && (info.flags & 0x10);
}

// Следит, чтобы помощник был в каждом нужном процессе: Windows их иногда перезапускает.
void Keeper() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (DWORD wait = 0; WaitForSingleObject(g_quit, wait) == WAIT_TIMEOUT; wait = 400) {
        const auto found = FindProcesses();
        int on = 0, failed = 0;
        for (Target& t : g_targets) {
            const auto it = found.find(t.name);
            const DWORD pid = it == found.end() ? 0 : it->second;
            if (pid != t.pid) {
                // Новый процесс ещё строит окно, даём ему время.
                t.next = t.pid ? GetTickCount64() + 2500 : 0;
                {
                    std::lock_guard lock(g_targetsLock);
                    Disconnect(t);
                }
                t.pid = pid;
                t.failures = 0;
            }
            ShowLog(t);
            if (!t.on && pid && GetTickCount64() >= t.next && !Asleep(pid)) {
                t.on = Connect(t);
                t.failures = t.on ? 0 : t.failures + 1;
                t.next = GetTickCount64() + std::min(60000, 1500 << std::min(t.failures, 6));
            }
            on += t.on;
            failed += t.failures >= 5;
        }
        if (on) {
            Tell(T(L"Стиль включён", L"The style is on"));
        } else if (failed) {
            Tell(T(L"Не удалось подключиться. Нужна Windows 11 22H2 или новее, и мог помешать антивирус",
                   L"Could not connect. Windows 11 22H2 or newer is required, or an antivirus got in the way"), true);
        } else {
            Tell(WaitingText());
        }
    }
    for (Target& t : g_targets)
        if (t.on) SetEvent(t.link[kStop]);
    const ULONGLONG end = GetTickCount64() + 8000;
    for (Target& t : g_targets) {
        // Спящий процесс вернёт прежний вид, когда проснётся: увидит, что настройщик закрыт.
        if (t.on && !Asleep(t.pid)) {
            const ULONGLONG now = GetTickCount64();
            WaitForSingleObject(t.link[kGone], now < end ? static_cast<DWORD>(end - now) : 0);
        }
        Disconnect(t);
    }
    if (SUCCEEDED(com)) CoUninitialize();
}

void Commit() {
    std::lock_guard lock(g_targetsLock);
    g_style = BuildRules();
    WriteAll(File(L"style.txt"), Narrow(g_style));
    for (Target& t : g_targets) {
        if (!t.on || !t.channel) continue;
        wcsncpy(t.channel->style, g_style.c_str(), std::size(t.channel->style) - 1);
        SetEvent(t.link[kApply]);
    }
}

// ---------------------------------------------------------------- Окно

constexpr COLORREF kGround = RGB(0x15, 0x18, 0x1C), kCard = RGB(0x1D, 0x21, 0x26), kRaised = RGB(0x2A, 0x30, 0x37), kLine = RGB(0x3A, 0x42, 0x4A),
                   kText = RGB(0xED, 0xEE, 0xEA), kMuted = RGB(0x9D, 0xA5, 0xAC), kAccent = RGB(0xF4, 0xA6, 0x3C), kOnAccent = RGB(0x1D, 0x14, 0x05),
                   kBad = RGB(0xF0, 0x83, 0x77);
constexpr int kWidth = 760;
constexpr UINT_PTR kApplyTimer = 1, kWatchTimer = 2;

int g_hot = -1, g_focus = -1, g_drag = -1, g_dpi = 96;
HFONT g_font, g_small, g_strong, g_title;

int S(int v) { return MulDiv(v, g_dpi, 96); }
RECT S(const RECT& r) { return { S(r.left), S(r.top), S(r.right), S(r.bottom) }; }

void Changed() {
    SaveOptions();
    g_tone = CurrentTone();
    InvalidateRect(g_window, nullptr, FALSE);
    SetTimer(g_window, kApplyTimer, 150, nullptr);  // пока ведут ползунок, панель не дёргаем
}

void PickColor() {
    static COLORREF custom[16];
    CHOOSECOLORW c{ sizeof c };
    c.hwndOwner = g_window;
    c.rgbResult = Ref(g_options.color);
    c.lpCustColors = custom;
    c.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&c)) return;
    g_options.color = GetRValue(c.rgbResult) << 16 | GetGValue(c.rgbResult) << 8 | GetBValue(c.rgbResult);
    g_options.tone = kOwn;
    Changed();
}

void MakeWidgets() {
    g_widgets.clear();
    g_titles = { { 24, 86, T(L"Готовые стили", L"Ready-made styles") }, { 392, 86, T(L"Фон", L"Background") }, { 392, 196, T(L"Цвет", L"Color") } };
    for (int i = 0; i < static_cast<int>(std::size(kPresets)); i++) {
        const Preset& p = kPresets[i];
        Add(Look::Preset, 24 + i % 2 * 176, 112 + i / 2 * 52, 168, 46, T(p.ru, p.en),
            [i] { return std::all_of(std::begin(kFields), std::end(kFields), [&](const Field& f) { return g_options.*f.value == kPresets[i].options.*f.value; }); },
            [i](int) { g_options = kPresets[i].options; Changed(); }, i);
    }
    Choice(392, 112, 110, &Options::background, kNative, T(L"Как в Windows", L"Windows"));
    Choice(509, 112, 110, &Options::background, kClear, T(L"Прозрачный", L"Clear"));
    Choice(626, 112, 110, &Options::background, kGlass, T(L"Стекло", L"Glass"));
    Choice(392, 152, 80, &Options::background, kGlow, T(L"Сияние", L"Glow"));
    Choice(480, 152, 80, &Options::background, kAcrylic, T(L"Матовый", L"Frosted"));
    Choice(568, 152, 80, &Options::background, kSolid, T(L"Цвет", L"Color"));
    Choice(656, 152, 80, &Options::background, kGradient, T(L"Градиент", L"Gradient"));
    const wchar_t* tones[] = { T(L"Свой", L"Own"), T(L"По обоям", L"Wallpaper"), T(L"По часам", L"Daytime") };
    for (int i = 0; i < 3; i++) Choice(392 + i * 117, 222, 110, &Options::tone, i, tones[i]);
    for (int i = 0; i < 7; i++) {
        const int color = kSwatches[i];
        Add(Look::Swatch, 392 + i * 44, 264, 36, 34, L"", [=] { return g_options.tone == kOwn && g_options.color == color; },
            [=](int) { g_options.color = color; g_options.tone = kOwn; Changed(); }, color);
    }
    Add(Look::Button, 392 + 7 * 44, 264, 36, 34, L"+", nullptr, [](int) { PickColor(); });
    Slider(310, &Options::density, 100, T(L"Плотность", L"Density"), L"%");
    Slider(338, &Options::radius, 30, T(L"Скругление", L"Corners"), L"");
    PluginWidgets();
    Add(Look::Button, 24, kHeight - 50, 168, 34, T(L"Свои правила", L"Custom rules"), nullptr, [](int) { OpenRules(); });
    Add(Look::Button, 200, kHeight - 50, 168, 34, T(L"Вернуть вид Windows", L"Back to Windows look"), nullptr, [](int) {
        g_options = {};
        g_options.background = kNative;
        g_options.menus = 0;
        Changed();
    });
}

void Text(HDC dc, const std::wstring& text, RECT box, HFONT font, COLORREF color, UINT how = DT_LEFT | DT_SINGLELINE | DT_VCENTER) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &box, how | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void Round(HDC dc, const RECT& r, COLORREF fill, COLORREF line, int radius) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, line);
    HGDIOBJ b = SelectObject(dc, brush), p = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(radius), S(radius));
    DeleteObject(SelectObject(dc, b));
    DeleteObject(SelectObject(dc, p));
}

// Кусочек рабочего стола: так стиль виден до щелчка.
void PaintPreview(HDC dc, const RECT& r, const Options& o) {
    const int tone = o.tone == kWallpaper ? WallpaperColor() : o.tone == kDaytime ? DaytimeColor() : o.color;
    const int partner = Partner(tone);
    const double d = o.density / 100.0;
    const double alpha = o.background == kClear ? 0 : o.background == kGlass ? 0.2 + d : o.background == kGlow ? 0.35 + 0.3 * d : d;
    const auto desk = [&](int x) { return Mix(0x2F6F9F, 0xC2607A, static_cast<double>(x - r.left) / (r.right - r.left)); };
    const auto fill = [&](const RECT& box, auto color) {
        for (int x = box.left; x < box.right; x++) {
            const RECT line = { x, box.top, x + 1, box.bottom };
            SetBkColor(dc, Ref(color(x)));
            ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &line, nullptr, 0, nullptr);
        }
    };
    HRGN clip = CreateRoundRectRgn(r.left, r.top, r.right, r.bottom, S(8), S(8));
    SelectClipRgn(dc, clip);
    fill(r, desk);
    const RECT part = PreviewPart(r, o);
    HRGN shape = CreateRoundRectRgn(part.left, part.top, part.right + 1, part.bottom + 1, S(o.radius / 2), S(o.radius / 2));
    ExtSelectClipRgn(dc, shape, RGN_AND);
    const auto plate = [&](int x) {
        const double t = static_cast<double>(x - part.left) / (part.right - part.left);
        return Mix(desk(x), o.background == kGradient ? Mix(tone, partner, t) : tone, alpha);
    };
    fill(part, plate);
    if (o.border) {
        HBRUSH line = CreateSolidBrush(Ref(Mix(plate((part.left + part.right) / 2), 0xFFFFFF, 0.3)));
        FrameRgn(dc, shape, line, 1, 1);
        DeleteObject(line);
    }
    PreviewDots(dc, part, o);
    SelectClipRgn(dc, nullptr);
    DeleteObject(shape);
    DeleteObject(clip);
}

void PaintWidget(HDC dc, size_t i) {
    const Widget& w = g_widgets[i];
    const RECT r = S(w.box);
    const bool on = w.on && w.on(), hot = g_hot == static_cast<int>(i), focus = g_focus == static_cast<int>(i);
    const COLORREF line = focus ? kText : on ? kAccent : hot ? kMuted : kLine;
    switch (w.look) {
        case Look::Preset:
            Round(dc, r, on ? kRaised : kCard, line);
            PaintPreview(dc, { r.left + S(8), r.top + S(8), r.left + S(76), r.bottom - S(8) }, kPresets[w.data].options);
            Text(dc, w.text, { r.left + S(86), r.top, r.right - S(6), r.bottom }, on ? g_strong : g_font, kText);
            break;
        case Look::Choice:
        case Look::Button:
            Round(dc, r, on || w.look == Look::Button ? kRaised : kGround, w.look == Look::Button && !hot && !focus ? kRaised : line);
            Text(dc, w.text, r, g_font, kText, DT_CENTER | DT_SINGLELINE | DT_VCENTER);
            break;
        case Look::Swatch:
            Round(dc, r, Ref(w.data), on ? kAccent : focus ? kText : hot ? kMuted : kLine);
            if (on) Round(dc, { r.left + 1, r.top + 1, r.right - 1, r.bottom - 1 }, Ref(w.data), kAccent);
            break;
        case Look::Slider: {
            const int value = g_options.*w.field, y = (r.top + r.bottom) / 2, x = r.left + MulDiv(r.right - r.left, value, w.data), k = S(7);
            Text(dc, std::to_wstring(value) + w.text, { r.right + S(12), r.top, r.right + S(52), r.bottom }, g_small, kMuted);
            Round(dc, { r.left, y - S(2), r.right, y + S(2) }, kLine, kLine, 4);
            Round(dc, { r.left, y - S(2), std::max<LONG>(x, r.left + S(4)), y + S(2) }, kAccent, kAccent, 4);
            Round(dc, { x - k, y - k, x + k, y + k }, kAccent, focus || hot ? kText : kAccent, 16);
            break;
        }
        case Look::Check: {
            const int side = S(18), top = (r.top + r.bottom - side) / 2;
            Round(dc, { r.left, top, r.left + side, top + side }, on ? kAccent : kCard, line, 8);
            if (on) {
                HPEN pen = CreatePen(PS_SOLID, std::max(2, S(2)), kOnAccent);
                HGDIOBJ old = SelectObject(dc, pen);
                MoveToEx(dc, r.left + S(4), top + S(9), nullptr);
                LineTo(dc, r.left + S(8), top + S(13));
                LineTo(dc, r.left + S(14), top + S(5));
                DeleteObject(SelectObject(dc, old));
            }
            Text(dc, w.text, { r.left + side + S(10), r.top, r.right, r.bottom }, g_font, kText);
            break;
        }
    }
}

void Paint(HDC dc) {
    RECT all;
    GetClientRect(g_window, &all);
    HBRUSH ground = CreateSolidBrush(kGround);
    FillRect(dc, &all, ground);
    DeleteObject(ground);
    Text(dc, kName, S(RECT{ 24, 16, 736, 48 }), g_title, kText);
    Text(dc, g_status, S(RECT{ 24, 50, 736, 72 }), g_small, g_bad ? kBad : kMuted);
    for (const Title& t : g_titles) Text(dc, t.text, S(RECT{ t.x, t.y, t.x + 340, t.y + 22 }), g_strong, kText);
    for (size_t i = 0; i < g_widgets.size(); i++) PaintWidget(dc, i);
}

void MakeFonts() {
    const auto font = [](int size, int weight) { return CreateFontW(-S(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    for (HFONT f : { g_font, g_small, g_strong, g_title })
        if (f) DeleteObject(f);
    g_font = font(14, FW_NORMAL), g_small = font(12, FW_NORMAL), g_strong = font(14, FW_SEMIBOLD), g_title = font(22, FW_SEMIBOLD);
}

int At(LPARAM l) {
    const POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    for (size_t i = 0; i < g_widgets.size(); i++) {
        RECT r = S(g_widgets[i].box);
        if (g_widgets[i].look == Look::Slider) InflateRect(&r, S(8), 0);
        if (PtInRect(&r, p)) return static_cast<int>(i);
    }
    return -1;
}

void Slide(int i, int x) {
    const RECT r = S(g_widgets[i].box);
    g_widgets[i].act(std::clamp(MulDiv(x - r.left, g_widgets[i].data, r.right - r.left), 0, g_widgets[i].data));
}

void Show() {
    RECT r = { 0, 0, S(kWidth), S(kHeight) };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0, g_dpi);
    MONITORINFO screen{ sizeof screen };
    GetMonitorInfoW(MonitorFromWindow(g_window, MONITOR_DEFAULTTONEAREST), &screen);
    const RECT& a = screen.rcWork;
    const int w = r.right - r.left, h = r.bottom - r.top;
    if (!IsWindowVisible(g_window))
        SetWindowPos(g_window, nullptr, a.left + (a.right - a.left - w) / 2, std::max<int>(a.top, a.top + (a.bottom - a.top - h) / 2), w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    // Первый вызов ShowWindow берёт режим из параметров процесса, а Colert запускает нас скрытыми.
    ShowWindow(g_window, SW_SHOWNORMAL);
    ShowWindow(g_window, SW_SHOWNORMAL);
    SetForegroundWindow(g_window);
}

LRESULT CALLBACK WindowProc(HWND window, UINT m, WPARAM w, LPARAM l) {
    const auto repaint = [&] { InvalidateRect(window, nullptr, FALSE); };
    switch (m) {
        case WM_OPEN: Show(); return 0;
        case WM_STATUS:
            g_status = reinterpret_cast<const wchar_t*>(l);
            g_bad = w != 0;
            repaint();
            return 0;
        case WM_TIMER:
            if (w == kApplyTimer) {
                KillTimer(window, kApplyTimer);
                Commit();
            } else if (const bool edited = RulesChanged(); edited || (g_options.tone != kOwn && CurrentTone() != g_tone)) {
                Commit();
                repaint();
            }
            return 0;
        case WM_MOUSEMOVE: {
            if (g_drag >= 0) {
                Slide(g_drag, GET_X_LPARAM(l));
                return 0;
            }
            TRACKMOUSEEVENT track{ sizeof track, TME_LEAVE, window, 0 };
            TrackMouseEvent(&track);
            const int hot = At(l);
            if (hot != std::exchange(g_hot, hot)) repaint();
            return 0;
        }
        case WM_MOUSELEAVE:
            g_hot = -1;
            repaint();
            return 0;
        case WM_LBUTTONDOWN:
            g_focus = -1;
            if (const int i = At(l); i >= 0) {
                if (g_widgets[i].look == Look::Slider) {
                    g_drag = i;
                    SetCapture(window);
                    Slide(i, GET_X_LPARAM(l));
                } else {
                    g_widgets[i].act(0);
                }
            }
            repaint();
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if (std::exchange(g_drag, -1) >= 0 && m == WM_LBUTTONUP) ReleaseCapture();
            return 0;
        case WM_KEYDOWN: {
            const int count = static_cast<int>(g_widgets.size());
            if (w == VK_TAB) g_focus = GetKeyState(VK_SHIFT) < 0 ? (g_focus <= 0 ? count - 1 : g_focus - 1) : (g_focus + 1) % count;
            if (w == VK_ESCAPE) ShowWindow(window, SW_HIDE);
            if (g_focus >= 0) {
                const bool slider = g_widgets[g_focus].look == Look::Slider;
                if ((w == VK_SPACE || w == VK_RETURN) && !slider) g_widgets[g_focus].act(0);
                if (slider && (w == VK_LEFT || w == VK_RIGHT)) {
                    const Widget& s = g_widgets[g_focus];
                    const int step = std::max(1, s.data / 30);
                    s.act(std::clamp(g_options.*s.field + (w == VK_LEFT ? -step : step), 0, s.data));
                }
            }
            repaint();
            return 0;
        }
        case WM_DISPLAYCHANGE: SetTimer(window, kApplyTimer, 2500, nullptr); return 0;  // панель перестраивается под новый экран
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC screen = BeginPaint(window, &ps);
            RECT r;
            GetClientRect(window, &r);
            HDC dc = CreateCompatibleDC(screen);
            HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
            HGDIOBJ old = SelectObject(dc, bitmap);
            Paint(dc);
            BitBlt(screen, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
            SelectObject(dc, old);
            DeleteObject(bitmap);
            DeleteDC(dc);
            EndPaint(window, &ps);
            return 0;
        }
        case WM_DPICHANGED: {
            g_dpi = HIWORD(w);
            const RECT& r = *reinterpret_cast<RECT*>(l);
            SetWindowPos(window, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            MakeFonts();
            repaint();
            return 0;
        }
        case WM_CLOSE:
            // Окно прячем, стиль продолжает работать.
            ShowWindow(window, SW_HIDE);
            return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        case WM_APP: DestroyWindow(window); return 0;
    }
    return DefWindowProcW(window, m, w, l);
}

void UiThread(HANDLE started) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.lpfnWndProc = WindowProc;
    type.hInstance = inst;
    type.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    type.lpszClassName = kWindowClass;
    RegisterClassW(&type);
    g_window = CreateWindowExW(0, type.lpszClassName, kName, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                               CW_USEDEFAULT, 10, 10, nullptr, nullptr, inst, nullptr);
    if (!g_window) {
        SetEvent(started);
        return;
    }
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(g_window, 20, &dark, sizeof dark);  // тёмный заголовок
    g_dpi = static_cast<int>(GetDpiForWindow(g_window));
    g_status = T(L"Подключаюсь", L"Connecting");
    const bool first = GetFileAttributesW(File(L"style.ini").c_str()) == INVALID_FILE_ATTRIBUTES;
    LoadOptions();
    MakeFonts();
    MakeWidgets();
    RulesChanged();
    SaveOptions();
    DeleteFileW(File(L"agent.log").c_str());  // осталось от первой версии
    for (const wchar_t* name : kProcesses) g_targets.push_back({ .name = name });
    Commit();
    SetTimer(g_window, kWatchTimer, 1500, nullptr);
    if (first) Show();
    SetEvent(started);
    std::thread keeper(Keeper);
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
    g_window = nullptr;
    SetEvent(g_quit);
    keeper.join();
    CoUninitialize();
}

// Процессы Windows загружают копию: иначе основной файл был бы занят и плагин нельзя было бы обновить.
bool MakeCopy() {
    wchar_t temp[MAX_PATH + 1];
    GetTempPathW(ARRAYSIZE(temp), temp);
    const std::wstring dir = std::wstring(temp) + L"Colert", start = dir + L"\\" + kWindowClass + L"-";
    CreateDirectoryW(dir.c_str(), nullptr);
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((start + L"*.dll").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do DeleteFileW((dir + L"\\" + found.cFileName).c_str());
        while (FindNextFileW(search, &found));
        FindClose(search);
    }
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(ThisModule(), self, MAX_PATH * 2);
    g_copy = start + std::to_wstring(GetCurrentProcessId()) + L".dll";
    if (!CopyFileW(self, g_copy.c_str(), FALSE)) return false;
    // Меню и центр уведомлений работают в песочнице и читают только то, что разрешено всем приложениям Windows.
    PACL old = nullptr, access = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetNamedSecurityInfoW(g_copy.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &old, nullptr, &descriptor) == ERROR_SUCCESS) {
        BYTE sids[2][SECURITY_MAX_SID_SIZE];
        EXPLICIT_ACCESSW allow[2]{};
        for (int i = 0; i < 2; i++) {
            auto* sid = reinterpret_cast<SID*>(sids[i]);
            SID_IDENTIFIER_AUTHORITY apps = { { 0, 0, 0, 0, 0, 15 } };
            InitializeSid(sid, &apps, 2);
            *GetSidSubAuthority(sid, 0) = 2;  // S-1-15-2-1 и S-1-15-2-2
            *GetSidSubAuthority(sid, 1) = i + 1;
            allow[i].grfAccessPermissions = GENERIC_READ | GENERIC_EXECUTE;
            allow[i].grfAccessMode = GRANT_ACCESS;
            allow[i].Trustee.TrusteeForm = TRUSTEE_IS_SID;
            allow[i].Trustee.ptstrName = reinterpret_cast<LPWSTR>(sid);
        }
        if (SetEntriesInAclW(2, allow, old, &access) == ERROR_SUCCESS)
            SetNamedSecurityInfoW(g_copy.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, access, nullptr);
        LocalFree(access);
        LocalFree(descriptor);
    }
    return true;
}

}  // namespace

// Через эту функцию Windows получает помощника.
extern "C" __declspec(dllexport) HRESULT WINAPI DllGetClassObject(REFCLSID type, REFIID id, void** out) {
    *out = nullptr;
    if (type != kAgentClass) return CLASS_E_CLASSNOTAVAILABLE;
    auto* factory = new agent::Factory;
    const HRESULT hr = factory->QueryInterface(id, out);
    factory->Release();
    return hr;
}
extern "C" __declspec(dllexport) HRESULT WINAPI DllCanUnloadNow() { return S_FALSE; }

BOOL ColertStart() {
    wchar_t target[256];
    if (GetEnvironmentVariableW(kTargetVariable, target, ARRAYSIZE(target))) {
        wchar_t* data = nullptr;
        const DWORD pid = wcstoul(target, &data, 10);
        ExitProcess(static_cast<UINT>(Inject(pid, data + 1)));
    }
    g_quit = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!MakeCopy()) {
        ColertLog(L"Не удалось подготовить файлы, ошибка %lu", GetLastError());
        return FALSE;
    }
    HANDLE started = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_ui = std::thread(UiThread, started);
    WaitForSingleObject(started, 8000);
    CloseHandle(started);
    return g_window != nullptr;
}

// Кнопка «Настроить» в Colert.
extern "C" __declspec(dllexport) void ColertOpen() {
    if (HWND w = g_window) PostMessageW(w, WM_OPEN, 0, 0);
}

void ColertStop() {
    if (HWND w = g_window) PostMessageW(w, WM_APP, 0, 0);
    if (g_ui.joinable()) g_ui.join();
    // Если Windows ещё держит копию, её удалит следующий запуск или удаление плагина.
    for (int i = 0; i < 10 && !DeleteFileW(g_copy.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(100);
}
