/*colert
id = "taskbar-styler"
name = "Стиль панели задач"
version = "1.0.0"
kind = "plugin"
summary = "Прозрачная, цветная или парящая панель задач Windows 11, которая умеет подстраиваться под обои и время суток"
author = "dizion"
license = "GPL-3.0-or-later"
tags = ["панель задач", "прозрачность", "тема", "оформление", "кастомизация", "остров", "обои", "taskbar", "styler", "theme", "transparent", "acrylic"]
icon = "https://raw.githubusercontent.com/ByDIZION/colert-plugins/main/drafts/taskbar-styler/icon.png"
photos = ["https://raw.githubusercontent.com/ByDIZION/colert-plugins/main/drafts/taskbar-styler/photos/1.png", "https://raw.githubusercontent.com/ByDIZION/colert-plugins/main/drafts/taskbar-styler/photos/2.png", "https://raw.githubusercontent.com/ByDIZION/colert-plugins/main/drafts/taskbar-styler/photos/3.png"]
libs = ["oleaut32", "uuid", "windowscodecs", "comdlg32", "dwmapi"]
description = """
Меняет вид панели задач Windows 11: фон, форму, цвет, часы и значки. Всё применяется сразу, перезагрузка не нужна.

• Шесть готовых стилей, каждый можно подправить под себя.
• Цвет сам подстраивается под обои или меняется в течение дня: утром тёплый, днём голубой, ночью тёмный.
• Форма «Остров»: панель с круглыми углами отрывается от края экрана.
• Можно скрыть линию сверху, дату, стрелку, язык и угловую полоску.
• «Свои правила» для тех, кто знает, как устроена панель: подойдут названия элементов из [этого справочника](https://github.com/ramensoftware/windows-11-taskbar-styling-guide).

Настройки открываются кнопкой «Настроить» в Colert. Если остановить или удалить плагин, панель станет прежней.

Нужна Windows 11 версии 22H2 или новее. Не включайте вместе с TranslucentTB и модом Windows 11 Taskbar Styler: они меняют то же самое.

Идея и названия элементов панели взяты у мода [Windows 11 Taskbar Styler](https://windhawk.net/mods/windows-11-taskbar-styler), его автор m417z. Код написан заново.
"""
changes = """
1.0.0 (29.12.2026)
- Первая версия.
"""
*/

// Плагин состоит из двух частей в одном файле.
//   Настройщик работает в процессе Colert: окно, цвета, правила.
//   Помощник работает внутри Проводника: получает от Windows дерево элементов панели и меняет их свойства.
// Помощника загружает сама Windows через интерфейс диагностики XAML, которым пользуется и Visual Studio.
// Функции системы плагин не перехватывает, а перед изменением запоминает прежнее значение и потом возвращает его.

#include <initguid.h>
#include <objbase.h>
#include <ocidl.h>
#include <oleauto.h>
#include <inspectable.h>
#include <winstring.h>
#include <xamlom.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

// {6E0F4C2B-93B1-4B7C-8D0E-5C1F2A7B9D34}
constexpr GUID kAgentClass = { 0x6e0f4c2b, 0x93b1, 0x4b7c, { 0x8d, 0x0e, 0x5c, 0x1f, 0x2a, 0x7b, 0x9d, 0x34 } };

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

HANDLE SharedEvent(const wchar_t* name, DWORD owner) {
    return CreateEventW(nullptr, FALSE, FALSE, (L"Local\\ColertTaskbar." + std::to_wstring(owner) + L"." + name).c_str());
}

// ================================================================ Помощник в Проводнике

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
    std::wstring text;
    bool used = false;
};
struct Saved {
    unsigned index = 0;
    bool local = false;  // значение стояло на самом элементе, его надо вернуть, а не просто убрать наше
    // Держим сам объект, а не его номер: номера Windows забывает и отдаёт другим объектам.
    std::shared_ptr<IInspectable> before;
    std::wstring now;
};
struct Element {
    std::wstring type, name;
    InstanceHandle parent = 0;
    std::map<std::wstring, Saved> saved;
};

std::atomic<long> g_objects = 0;
std::mutex g_lock;
std::map<InstanceHandle, Element> g_tree;
std::vector<Rule> g_rules;
std::wstring g_dir;
DWORD g_owner = 0;
std::atomic<int> g_seen = 0, g_changed = 0, g_failed = 0;

Ptr<IVisualTreeService3> g_service;
Ptr<IXamlDiagnostics> g_diagnostics;

void Log(const std::wstring& text) { WriteAll(g_dir + L"\\agent.log", Narrow(text) + "\n", OPEN_ALWAYS); }

std::wstring Code(HRESULT hr) {
    wchar_t code[16];
    swprintf(code, 16, L"%08lX", static_cast<unsigned long>(hr));
    return code;
}

// Правила: строка без отступа это путь к элементу, под ней строки с отступом «Свойство = значение».
std::vector<Rule> ParseRules(const std::wstring& text) {
    std::vector<Rule> rules;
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
        for (const std::wstring& one : Split(line, L',')) {
            Rule rule;
            rule.text = one;
            for (const std::wstring& part : Split(one, L'>')) {
                const size_t hash = part.find(L'#');
                rule.path.push_back({ part.substr(0, hash), hash == std::wstring::npos ? L"" : part.substr(hash + 1) });
            }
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
std::map<std::wstring, std::wstring> Wanted(InstanceHandle handle) {
    std::map<std::wstring, std::wstring> wanted;
    for (Rule& rule : g_rules) {
        InstanceHandle at = handle;
        bool fits = true;
        for (size_t i = rule.path.size(); i-- > 0 && fits;) {
            const auto it = g_tree.find(at);
            fits = it != g_tree.end() && Matches(rule.path[i], it->second);
            if (fits) at = it->second.parent;
        }
        if (!fits) continue;
        rule.used = true;
        for (const auto& [name, value] : rule.values) wanted[name] = value;
    }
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
constexpr GUID kXamlReader = { 0x9891c6bd, 0x534f, 0x4955, { 0xb8, 0x5a, 0x8a, 0x8d, 0xc0, 0xdc, 0xa6, 0x02 } };

HRESULT LoadXaml(std::wstring xaml, InstanceHandle& made) {
    // Пространство имён дописываем сами, чтобы правила были короче.
    if (xaml.find(L"xmlns=") == std::wstring::npos)
        xaml.insert(xaml.find_first_of(L" />", 1), L" xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"");
    static const HMODULE base = GetModuleHandleW(L"combase.dll");
    static const auto make = reinterpret_cast<HRESULT(WINAPI*)(PCWSTR, UINT32, HSTRING*)>(reinterpret_cast<void*>(GetProcAddress(base, "WindowsCreateString")));
    static const auto drop = reinterpret_cast<HRESULT(WINAPI*)(HSTRING)>(reinterpret_cast<void*>(GetProcAddress(base, "WindowsDeleteString")));
    static const auto factory = reinterpret_cast<HRESULT(WINAPI*)(HSTRING, REFIID, void**)>(reinterpret_cast<void*>(GetProcAddress(base, "RoGetActivationFactory")));
    if (!make || !drop || !factory) return E_NOTIMPL;
    HSTRING type = nullptr, text = nullptr;
    constexpr std::wstring_view name = L"Windows.UI.Xaml.Markup.XamlReader";
    make(name.data(), static_cast<UINT32>(name.size()), &type);
    make(xaml.data(), static_cast<UINT32>(xaml.size()), &text);
    Ptr<IXamlReaderStatics> reader;
    Ptr<IInspectable> object;
    HRESULT hr = factory(type, kXamlReader, reinterpret_cast<void**>(&reader.p));
    if (SUCCEEDED(hr)) hr = reader->Load(text, &object.p);
    if (SUCCEEDED(hr)) hr = g_diagnostics->GetHandleFromIInspectable(object.p, &made);
    drop(type);
    drop(text);
    return hr;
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

std::shared_ptr<IInspectable> CurrentValue(InstanceHandle handle, unsigned index) {
    InstanceHandle value = 0;
    IInspectable* object = nullptr;
    if (FAILED(g_service->GetProperty(handle, index, &value)) || !value || FAILED(g_diagnostics->GetIInspectableFromHandle(value, &object))) return {};
    return { object, [](IInspectable* p) { if (p) p->Release(); } };
}

HRESULT Restore(InstanceHandle handle, const Saved& s) {
    InstanceHandle value = 0;
    if (!s.local || !s.before || FAILED(g_diagnostics->GetHandleFromIInspectable(s.before.get(), &value))) return g_service->ClearProperty(handle, s.index);
    return g_service->SetProperty(handle, value, s.index);
}

// Приводит один элемент к правилам. Работает в том потоке, где живёт элемент, и не держит g_lock во время вызовов XAML.
void Dress(InstanceHandle handle) {
    std::map<std::wstring, std::wstring> wanted;
    std::map<std::wstring, Saved> saved;
    std::wstring who;
    {
        std::lock_guard lock(g_lock);
        wanted = Wanted(handle);
        const Element& e = g_tree[handle];
        saved = e.saved;
        who = e.type + L"#" + e.name;
    }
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
        if (old != saved.end() && old->second.now == value) continue;
        const Property p = FindProperty(handle, name);
        if (!p.found) {
            Log(who + L": нет свойства " + name);
            g_failed++;
            continue;
        }
        InstanceHandle made = 0;
        HRESULT hr = p.type.ends_with(L".Brush") ? MakeBrush(value, made) : Create(p.type, value, made);
        Saved s = old == saved.end() ? Saved{ p.index, p.local, p.local ? CurrentValue(handle, p.index) : nullptr, L"" } : old->second;
        if (SUCCEEDED(hr)) hr = g_service->SetProperty(handle, made, p.index);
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
    if (const auto it = g_tree.find(handle); it != g_tree.end()) it->second.saved = saved;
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
            std::lock_guard lock(g_lock);
            g_tree.erase(element.Handle);
            return S_OK;
        }
        g_seen++;
        {
            std::lock_guard lock(g_lock);
            Element& e = g_tree[element.Handle];
            const std::wstring type = element.Type ? element.Type : L"";
            if (e.type != type) e = {};  // по этому адресу уже другой элемент
            e.type = type;
            e.name = element.Name ? element.Name : L"";
            e.parent = relation.Parent;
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
bool Apply(Watcher* watcher, const std::wstring& style) {
    static bool advised = false;
    if (advised) g_service->UnadviseVisualTreeChange(watcher);
    auto rules = ParseRules(style);
    {
        std::lock_guard lock(g_lock);
        g_rules = std::move(rules);
    }
    g_seen = g_changed = g_failed = 0;
    HRESULT hr;
    {
        quiet::Scope quiet;
        static bool told = false;
        if (!quiet::t_on && !std::exchange(told, true)) Log(L"Диагностику композиции выключить не удалось");
        hr = g_service->AdviseVisualTreeChange(watcher);
    }
    advised = SUCCEEDED(hr);
    wchar_t text[160];
    swprintf(text, 160, L"Элементов %d, изменено %d, ошибок %d, код %08lX", g_seen.load(), g_changed.load(), g_failed.load(),
             static_cast<unsigned long>(hr));
    Log(text);
    return advised;
}

DWORD WINAPI Main(void*) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HANDLE ready = SharedEvent(L"ready", g_owner), apply = SharedEvent(L"apply", g_owner), stop = SharedEvent(L"stop", g_owner),
           gone = SharedEvent(L"gone", g_owner), owner = OpenProcess(SYNCHRONIZE, FALSE, g_owner);
    auto* watcher = new Watcher;
    const std::wstring style = g_dir + L"\\style.txt";
    Apply(watcher, Wide(ReadAll(style)));
    SetEvent(ready);
    HANDLE events[] = { stop, owner, apply };  // если настройщик пропал, тоже возвращаем всё как было
    while (owner && WaitForMultipleObjects(3, events, FALSE, INFINITE) == WAIT_OBJECT_0 + 2) {
        Apply(watcher, Wide(ReadAll(style)));
        SetEvent(ready);
    }
    Apply(watcher, L"");
    g_service->UnadviseVisualTreeChange(watcher);
    g_service.Reset();
    g_diagnostics.Reset();
    watcher->Release();
    // Выгружаемся, только если Windows больше не держит наши объекты. Иначе остаёмся в памяти: это безвредно.
    for (int i = 0; i < 30 && g_objects > 0; i++) Sleep(100);
    const bool free = g_objects == 0;
    Log(free ? L"Панель как была, помощник выгружен" : L"Панель как была, помощник остался в памяти");
    for (HANDLE h : { ready, apply, stop, owner })
        if (h) CloseHandle(h);
    if (SUCCEEDED(com)) CoUninitialize();
    Sleep(300);
    SetEvent(gone);
    CloseHandle(gone);
    {
        std::lock_guard lock(g_lock);
        g_tree.clear();
        g_rules.clear();
    }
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
        // Настройщик передаёт свой номер процесса и папку с правилами.
        BSTR data = nullptr;
        g_diagnostics->GetInitializationData(&data);
        const std::wstring text = data ? data : L"";
        SysFreeString(data);
        const size_t bar = text.find(L'|');
        if (bar == std::wstring::npos || FAILED(site->QueryInterface(__uuidof(IVisualTreeService3), reinterpret_cast<void**>(&g_service.p)))) {
            g_diagnostics.Reset();
            return E_FAIL;
        }
        g_owner = wcstoul(text.c_str(), nullptr, 10);
        g_dir = text.substr(bar + 1);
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

enum Background { kNative, kClear, kSolid, kAcrylic, kGradient };
enum Tone { kOwn, kWallpaper, kDaytime };

struct Options {
    int background = kClear, tone = kOwn, color = 0x2A3037, density = 70, island = 0, round = 0, text = 0;
    int noLine = 1, accent = 0, noDate = 0, noChevron = 0, noLanguage = 0, noCorner = 0;
};

struct Field {
    const wchar_t* name;
    int Options::*value;
    int max;
};
constexpr Field kFields[] = {
    { L"background", &Options::background, 4 }, { L"tone", &Options::tone, 2 },          { L"color", &Options::color, 0xFFFFFF },
    { L"density", &Options::density, 100 },     { L"island", &Options::island, 1 },      { L"round", &Options::round, 1 },
    { L"text", &Options::text, 2 },             { L"noLine", &Options::noLine, 1 },      { L"accent", &Options::accent, 1 },
    { L"noDate", &Options::noDate, 1 },         { L"noChevron", &Options::noChevron, 1 }, { L"noLanguage", &Options::noLanguage, 1 },
    { L"noCorner", &Options::noCorner, 1 },
};

struct Preset {
    const wchar_t *ru, *en;
    Options options;
};
const Preset kPresets[] = {
    { L"Стекло", L"Glass", {} },
    { L"Остров", L"Island", { .background = kSolid, .color = 0x1D2126, .density = 88, .island = 1, .round = 1 } },
    { L"Закат", L"Sunset", { .background = kGradient, .color = 0xD2566E, .density = 85, .accent = 1 } },
    { L"Хвоя", L"Pine", { .background = kAcrylic, .color = 0x1F5B3F, .density = 55, .accent = 1 } },
    { L"По обоям", L"Wallpaper", { .background = kAcrylic, .tone = kWallpaper, .density = 55, .island = 1, .round = 1, .accent = 1 } },
    { L"Сутки", L"Daytime", { .background = kGradient, .tone = kDaytime, .density = 85, .accent = 1 } },
};
constexpr int kSwatches[] = { 0x1D2126, 0x1F5B3F, 0x1D4E89, 0x5B3FA0, 0xD2566E, 0xC7772E, 0xE8E6DF };

HWND g_window;
Options g_options;
int g_tone = 0;  // цвет, который получился с учётом обоев и времени
std::wstring g_status;
bool g_bad = false;
std::thread& g_ui = *new std::thread;
HANDLE g_ready, g_apply, g_stop, g_gone, g_quit;
std::wstring g_copy;  // библиотека, которую загружает Проводник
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

std::wstring BuildRules() {
    const Options& o = g_options;
    g_tone = CurrentTone();
    const double alpha = o.density / 100.0;
    std::wstring s;
    std::wstring bar;
    if (o.background == kClear) bar += L"  Fill = Transparent\n";
    if (o.background == kSolid) bar += L"  Fill = " + Hex(g_tone, alpha) + L"\n";
    if (o.background == kAcrylic) bar += L"  Fill = acrylic(" + Hex(g_tone) + L", " + std::to_wstring(alpha) + L", " + Hex(g_tone, 0.4 + 0.6 * alpha) + L")\n";
    if (o.background == kGradient) bar += L"  Fill = gradient(" + Hex(g_tone, alpha) + L", " + Hex(Partner(g_tone), alpha) + L")\n";
    if (o.island) bar += L"  RadiusX = 14\n  RadiusY = 14\n  Margin = 6,3,6,3\n";
    if (!bar.empty()) s += L"Taskbar.TaskbarFrame > Grid#RootGrid > Taskbar.TaskbarBackground > Grid > Rectangle#BackgroundFill\n" + bar;
    if (o.noLine || o.island) s += L"Rectangle#BackgroundStroke\n  Visibility = Collapsed\n";
    if (o.round) s += L"Border#BackgroundElement\n  CornerRadius = 18\n";
    if (o.accent) {
        const int accent = Light(g_tone) < 0.6 ? Mix(g_tone, 0xFFFFFF, 0.55) : g_tone;
        s += L"Rectangle#RunningIndicator\n  Fill = " + Hex(accent) + L"\n";
    }
    if (o.text) {
        s += L"TextBlock#TimeInnerTextBlock, TextBlock#DateInnerTextBlock, TextBlock#InnerTextBlock, TextBlock#LabelControl, TextBlock#SearchBoxTextBlock\n";
        s += o.text == 1 ? L"  Foreground = #FFFFFFFF\n" : L"  Foreground = #FF101010\n";
    }
    const auto hide = [&](int on, const wchar_t* what) {
        if (on) s += std::wstring(what) + L"\n  Visibility = Collapsed\n";
    };
    hide(o.noDate, L"TextBlock#DateInnerTextBlock");
    hide(o.noChevron, L"SystemTray.Stack#NotifyIconStack");
    hide(o.noLanguage, L"SystemTray.Stack#NonActivatableStack");
    hide(o.noCorner, L"SystemTray.Stack#ShowDesktopStack");
    return s + L"\n" + Wide(ReadAll(File(L"rules.txt")));
}

const wchar_t* RulesHelp() {
    return T(L"// Свои правила. Сохраните файл, и они применятся сразу.\n"
             L"// Строка без отступа: путь к элементу панели. Под ней с отступом: Свойство = значение.\n"
             L"// Названия элементов: https://github.com/ramensoftware/windows-11-taskbar-styling-guide\n"
             L"// Цвет: #AARRGGBB, acrylic(#FF203040, 0.5) или gradient(#FF203040, #FF804060).\n"
             L"// Состояния (со знаком @), переменные и [условия] из справочника не поддерживаются.\n//\n"
             L"// Пример: часы крупнее и жёлтые. Уберите // в начале двух строк.\n"
             L"//TextBlock#TimeInnerTextBlock\n//  Foreground = #FFFFD54A\n",
             L"// Your own rules. Save the file and they apply at once.\n"
             L"// A line without indent is the path to a taskbar element. Indented lines below it: Property = value.\n"
             L"// Element names: https://github.com/ramensoftware/windows-11-taskbar-styling-guide\n"
             L"// Colors: #AARRGGBB, acrylic(#FF203040, 0.5) or gradient(#FF203040, #FF804060).\n"
             L"// States (with @), variables and [conditions] from the guide are not supported.\n//\n"
             L"// Example: a yellow clock. Remove // from the two lines.\n"
             L"//TextBlock#TimeInnerTextBlock\n//  Foreground = #FFFFD54A\n");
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

// ---------------------------------------------------------------- Связь с Проводником

void Tell(const wchar_t* text, bool bad = false) {
    // Строки постоянные, поэтому указатель можно передать в поток окна.
    if (HWND w = g_window) PostMessageW(w, WM_STATUS, bad, reinterpret_cast<LPARAM>(text));
    ColertLog(L"%ls", text);
}

void ShowAgentLog() {
    static size_t shown = 0;
    const std::string log = ReadAll(File(L"agent.log"));
    if (log.size() < shown) shown = 0;
    for (const std::wstring& line : Split(Wide(log.substr(shown)), L'\n'))
        if (!line.empty()) ColertLog(L"%ls", line.c_str());
    shown = log.size();
}

using Initialize = HRESULT(WINAPI*)(PCWSTR, DWORD, PCWSTR, PCWSTR, CLSID, PCWSTR);

HRESULT Inject(DWORD explorer, const std::wstring& data) {
    HMODULE xaml = LoadLibraryExW(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto start = xaml ? reinterpret_cast<Initialize>(reinterpret_cast<void*>(GetProcAddress(xaml, "InitializeXamlDiagnosticsEx"))) : nullptr;
    if (!start) return E_NOTIMPL;
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(ThisModule(), self, MAX_PATH * 2);
    HRESULT hr = E_FAIL;
    // Номер свободного подключения заранее неизвестен, поэтому перебираем.
    // Если панель ещё не построена, не найдётся ни одно: тогда лучше подождать и начать сначала.
    const ULONGLONG end = GetTickCount64() + 8000;
    for (int i = 1; i <= 500 && GetTickCount64() < end; i++) {
        hr = start((L"VisualDiagConnection" + std::to_wstring(i)).c_str(), explorer, nullptr, self, kAgentClass, data.c_str());
        if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) break;
    }
    return hr;
}

// Подключение иногда зависает, если Проводник ещё запускается. Поэтому подключаемся из отдельного процесса:
// тот же colert.exe с той же библиотекой, но с номером Проводника в переменной.
constexpr wchar_t kTarget[] = L"COLERT_TASKBAR_TARGET";

bool Connect(DWORD explorer) {
    wchar_t exe[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
    std::wstring line = L"\"" + std::wstring(exe) + L"\" --run \"" + g_copy + L"\"";
    SetEnvironmentVariableW(kTarget, (std::to_wstring(explorer) + L" " + std::to_wstring(GetCurrentProcessId()) + L"|" + ColertDataDir()).c_str());
    STARTUPINFOW si{ sizeof si };
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    SetEnvironmentVariableW(kTarget, nullptr);
    if (!ok) return false;
    HANDLE wait[] = { g_ready, g_quit };
    const bool ready = WaitForMultipleObjects(2, wait, FALSE, 12000) == WAIT_OBJECT_0;
    if (WaitForSingleObject(pi.hProcess, ready ? 2000 : 0) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    if (!ready) ColertLog(L"Проводник не принял помощника: %08lX", code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return ready;
}

// Следит, чтобы помощник был в текущем Проводнике: тот иногда перезапускается.
void Keeper() {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    DWORD dressed = 0;
    int failures = 0;
    for (DWORD wait = 0; WaitForSingleObject(g_quit, wait) == WAIT_TIMEOUT; wait = 2000) {
        DWORD explorer = 0;
        GetWindowThreadProcessId(FindWindowW(L"Shell_TrayWnd", nullptr), &explorer);
        if (!explorer || explorer == dressed || failures >= 6) {
            ShowAgentLog();
            continue;
        }
        if (dressed) {
            // Новый Проводник ещё строит панель.
            dressed = 0;
            if (WaitForSingleObject(g_quit, 3000) == WAIT_OBJECT_0) break;
        }
        ResetEvent(g_ready);
        if (Connect(explorer)) {
            dressed = explorer;
            failures = 0;
            ShowAgentLog();
            Tell(T(L"Стиль включён", L"The style is on"));
            continue;
        }
        failures++;
        ShowAgentLog();
        if (failures == 6) Tell(T(L"Не удалось подключиться к панели задач. Нужна Windows 11 22H2 или новее, и мог помешать антивирус",
                                  L"Could not reach the taskbar. Windows 11 22H2 or newer is required, or an antivirus got in the way"), true);
    }
    SetEvent(g_stop);
    if (dressed) WaitForSingleObject(g_gone, 9000);
    ShowAgentLog();
    if (SUCCEEDED(com)) CoUninitialize();
}

void Commit() {
    WriteAll(File(L"style.txt"), Narrow(BuildRules()));
    SetEvent(g_apply);
}

// ---------------------------------------------------------------- Окно

constexpr COLORREF kGround = RGB(0x15, 0x18, 0x1C), kCard = RGB(0x1D, 0x21, 0x26), kRaised = RGB(0x2A, 0x30, 0x37), kLine = RGB(0x3A, 0x42, 0x4A),
                   kText = RGB(0xED, 0xEE, 0xEA), kMuted = RGB(0x9D, 0xA5, 0xAC), kAccent = RGB(0xF4, 0xA6, 0x3C), kOnAccent = RGB(0x1D, 0x14, 0x05),
                   kBad = RGB(0xF0, 0x83, 0x77);
constexpr int kWidth = 760, kHeight = 612;
constexpr UINT_PTR kApplyTimer = 1, kWatchTimer = 2;

enum class Look { Preset, Choice, Swatch, Slider, Check, Button };
struct Widget {
    Look look;
    RECT box;  // при 96 dpi
    std::wstring text;
    std::function<bool()> on;
    std::function<void(int)> act;  // для ползунка новое значение, для остальных ноль
    int data = 0;
};
std::vector<Widget> g_widgets;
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
    const auto add = [](Look look, int x, int y, int w, int h, const wchar_t* text, std::function<bool()> on, std::function<void(int)> act, int data = 0) {
        g_widgets.push_back({ look, { x, y, x + w, y + h }, text, std::move(on), std::move(act), data });
    };
    for (int i = 0; i < 6; i++) {
        const Preset& p = kPresets[i];
        add(Look::Preset, 24 + i % 2 * 176, 112 + i / 2 * 62, 168, 54, T(p.ru, p.en),
            [i] { return std::all_of(std::begin(kFields), std::end(kFields), [&](const Field& f) { return g_options.*f.value == kPresets[i].options.*f.value; }); },
            [i](int) { g_options = kPresets[i].options; Changed(); }, i);
    }
    const auto choice = [&](int x, int y, int w, int Options::*field, int value, const wchar_t* text) {
        add(Look::Choice, x, y, w, 34, text, [=] { return g_options.*field == value; }, [=](int) { g_options.*field = value; Changed(); });
    };
    choice(24, 336, 168, &Options::island, 0, T(L"Полоса", L"Strip"));
    choice(200, 336, 168, &Options::island, 1, T(L"Остров", L"Island"));
    choice(24, 410, 168, &Options::round, 0, T(L"Обычные", L"Regular"));
    choice(200, 410, 168, &Options::round, 1, T(L"Круглые", L"Rounded"));

    const wchar_t* backgrounds[] = { T(L"Как в Windows", L"Windows"), T(L"Прозрачный", L"Clear"), T(L"Цвет", L"Color"), T(L"Матовый", L"Frosted"), T(L"Градиент", L"Gradient") };
    for (int i = 0; i < 3; i++) choice(392 + i * 117, 112, 110, &Options::background, i, backgrounds[i]);
    for (int i = 3; i < 5; i++) choice(392 + (i - 3) * 176, 152, 168, &Options::background, i, backgrounds[i]);
    const wchar_t* tones[] = { T(L"Свой", L"Own"), T(L"По обоям", L"Wallpaper"), T(L"По часам", L"Daytime") };
    for (int i = 0; i < 3; i++) choice(392 + i * 117, 228, 110, &Options::tone, i, tones[i]);
    for (int i = 0; i < 7; i++) {
        const int color = kSwatches[i];
        add(Look::Swatch, 392 + i * 44, 270, 36, 34, L"", [=] { return g_options.tone == kOwn && g_options.color == color; },
            [=](int) { g_options.color = color; g_options.tone = kOwn; Changed(); }, color);
    }
    add(Look::Button, 392 + 7 * 44, 270, 36, 34, L"+", nullptr, [](int) { PickColor(); });
    add(Look::Slider, 500, 322, 190, 28, L"", nullptr, [](int v) { if (g_options.density != v) { g_options.density = v; Changed(); } });
    const wchar_t* texts[] = { T(L"Сами", L"Auto"), T(L"Белые", L"White"), T(L"Чёрные", L"Black") };
    for (int i = 0; i < 3; i++) choice(392 + i * 117, 410, 110, &Options::text, i, texts[i]);

    const auto check = [&](int x, int y, int Options::*field, const wchar_t* text) {
        add(Look::Check, x, y, 344, 28, text, [=] { return g_options.*field != 0; }, [=](int) { g_options.*field = !(g_options.*field); Changed(); });
    };
    check(24, 460, &Options::noLine, T(L"Убрать линию над панелью", L"Remove the line above the taskbar"));
    check(24, 490, &Options::accent, T(L"Полоски приложений в цвет панели", L"Tint the app indicators"));
    check(24, 520, &Options::noCorner, T(L"Убрать угол «Показать рабочий стол»", L"Remove the Show desktop corner"));
    check(392, 460, &Options::noDate, T(L"Скрыть дату", L"Hide the date"));
    check(392, 490, &Options::noChevron, T(L"Скрыть стрелку у значков", L"Hide the tray arrow"));
    check(392, 520, &Options::noLanguage, T(L"Скрыть язык", L"Hide the language"));
    add(Look::Button, 24, 562, 168, 34, T(L"Свои правила", L"Custom rules"), nullptr, [](int) { OpenRules(); });
    add(Look::Button, 200, 562, 168, 34, T(L"Вернуть вид Windows", L"Back to Windows look"), nullptr, [](int) {
        g_options = {};
        g_options.background = kNative;
        g_options.noLine = 0;
        Changed();
    });
}

void Text(HDC dc, const std::wstring& text, RECT box, HFONT font, COLORREF color, UINT how = DT_LEFT | DT_SINGLELINE | DT_VCENTER) {
    SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &box, how | DT_NOPREFIX | DT_END_ELLIPSIS);
}

void Round(HDC dc, const RECT& r, COLORREF fill, COLORREF line, int radius = 12) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, line);
    HGDIOBJ b = SelectObject(dc, brush), p = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(radius), S(radius));
    DeleteObject(SelectObject(dc, b));
    DeleteObject(SelectObject(dc, p));
}

// Кусочек рабочего стола с панелью: так стиль виден до щелчка.
void PaintPreview(HDC dc, const RECT& r, const Options& o) {
    const int tone = o.tone == kWallpaper ? WallpaperColor() : o.tone == kDaytime ? DaytimeColor() : o.color;
    const int desk = 0x35526E, partner = Partner(tone);
    const double alpha = o.background == kClear ? 0 : o.density / 100.0;
    HRGN clip = CreateRoundRectRgn(r.left, r.top, r.right, r.bottom, S(8), S(8));
    SelectClipRgn(dc, clip);
    HBRUSH back = CreateSolidBrush(Ref(desk));
    FillRect(dc, &r, back);
    DeleteObject(back);
    RECT bar = { r.left, r.bottom - S(16), r.right, r.bottom };
    if (o.island) bar = { r.left + S(4), r.bottom - S(18), r.right - S(4), r.bottom - S(3) };
    if (o.island) {
        Round(dc, bar, Ref(Mix(desk, tone, alpha)), Ref(Mix(desk, tone, alpha)), 8);
    } else {
        for (int x = bar.left; x < bar.right; x++) {
            const double t = static_cast<double>(x - bar.left) / (bar.right - bar.left);
            const RECT line = { x, bar.top, x + 1, bar.bottom };
            SetBkColor(dc, Ref(Mix(desk, o.background == kGradient ? Mix(tone, partner, t) : tone, alpha)));
            ExtTextOutW(dc, 0, 0, ETO_OPAQUE, &line, nullptr, 0, nullptr);
        }
    }
    const int middle = (bar.left + bar.right) / 2, y = (bar.top + bar.bottom) / 2;
    for (int i = -1; i <= 1; i++) Round(dc, { middle + S(i * 10 - 3), y - S(3), middle + S(i * 10 + 3), y + S(3) }, RGB(255, 255, 255), RGB(255, 255, 255), o.round ? 6 : 2);
    SelectClipRgn(dc, nullptr);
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
            const int y = (r.top + r.bottom) / 2, x = r.left + (r.right - r.left) * g_options.density / 100, k = S(8);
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
    Text(dc, T(L"Стиль панели задач", L"Taskbar style"), S(RECT{ 24, 16, 736, 48 }), g_title, kText);
    Text(dc, g_status, S(RECT{ 24, 50, 736, 72 }), g_small, g_bad ? kBad : kMuted);
    const struct {
        int x, y;
        const wchar_t* text;
    } titles[] = { { 24, 86, T(L"Готовые стили", L"Ready-made styles") }, { 24, 310, T(L"Форма", L"Shape") },
                   { 24, 384, T(L"Кнопки", L"Buttons") },                  { 392, 86, T(L"Фон", L"Background") },
                   { 392, 202, T(L"Цвет", L"Color") },                    { 392, 325, T(L"Плотность", L"Density") },
                   { 392, 384, T(L"Часы и значки", L"Clock and icons") } };
    for (const auto& t : titles) Text(dc, t.text, S(RECT{ t.x, t.y, t.x + 340, t.y + 22 }), g_strong, kText);
    Text(dc, std::to_wstring(g_options.density) + L"%", S(RECT{ 696, 322, 740, 350 }), g_small, kMuted);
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
    g_widgets[i].act(std::clamp(MulDiv(x - r.left, 100, r.right - r.left), 0, 100));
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
                if (slider && (w == VK_LEFT || w == VK_RIGHT)) g_widgets[g_focus].act(std::clamp(g_options.density + (w == VK_LEFT ? -5 : 5), 0, 100));
            }
            repaint();
            return 0;
        }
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
    type.lpszClassName = L"ColertTaskbarStyler";
    RegisterClassW(&type);
    g_window = CreateWindowExW(0, type.lpszClassName, T(L"Стиль панели задач", L"Taskbar style"), WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT,
                               CW_USEDEFAULT, 10, 10, nullptr, nullptr, inst, nullptr);
    if (!g_window) {
        SetEvent(started);
        return;
    }
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(g_window, 20, &dark, sizeof dark);  // тёмный заголовок
    g_dpi = static_cast<int>(GetDpiForWindow(g_window));
    g_status = T(L"Подключаюсь к панели задач", L"Connecting to the taskbar");
    const bool first = GetFileAttributesW(File(L"style.ini").c_str()) == INVALID_FILE_ATTRIBUTES;
    LoadOptions();
    MakeFonts();
    MakeWidgets();
    RulesChanged();
    SaveOptions();
    WriteAll(File(L"agent.log"), "");
    WriteAll(File(L"style.txt"), Narrow(BuildRules()));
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

// Проводник загружает копию: иначе основной файл был бы занят и плагин нельзя было бы обновить.
bool MakeCopy() {
    const std::wstring dir = ColertDataDir();
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW((dir + L"\\agent-*.dll").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do DeleteFileW((dir + L"\\" + found.cFileName).c_str());
        while (FindNextFileW(search, &found));
        FindClose(search);
    }
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(ThisModule(), self, MAX_PATH * 2);
    g_copy = dir + L"\\agent-" + std::to_wstring(GetCurrentProcessId()) + L".dll";
    return CopyFileW(self, g_copy.c_str(), FALSE);
}

}  // namespace

// Через эту функцию Windows получает помощника внутри Проводника.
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
    wchar_t target[MAX_PATH * 4];
    if (GetEnvironmentVariableW(kTarget, target, ARRAYSIZE(target))) {
        wchar_t* data = nullptr;
        const DWORD explorer = wcstoul(target, &data, 10);
        ExitProcess(static_cast<UINT>(Inject(explorer, data + 1)));
    }
    const DWORD self = GetCurrentProcessId();
    g_ready = SharedEvent(L"ready", self), g_apply = SharedEvent(L"apply", self), g_stop = SharedEvent(L"stop", self), g_gone = SharedEvent(L"gone", self);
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
    // Если Проводник ещё держит копию, её удалит следующий запуск или удаление плагина.
    for (int i = 0; i < 10 && !DeleteFileW(g_copy.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(100);
}
