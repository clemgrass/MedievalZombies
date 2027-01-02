// Lo que los tests le preguntan a Windows. En Linux, system_linux.cpp.

#include "mz/test/environment.h"
#include "mz/test/files.h"
#include "mz/test/memory.h"

#include <gtest/gtest.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// Necesita los tipos de windows.h: va después.
#include <psapi.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace mz::test {

std::size_t page_size() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return info.dwPageSize;
}

std::size_t resident_pages(std::byte *data, std::size_t size) {
    std::vector<PSAPI_WORKING_SET_EX_INFORMATION> pages(page_count(size));
    for (std::size_t i = 0; i < pages.size(); ++i) {
        pages[i].VirtualAddress = data + (i * page_size());
    }
    const auto bytes = static_cast<DWORD>(pages.size() * sizeof(pages[0]));
    if (QueryWorkingSetEx(GetCurrentProcess(), pages.data(), bytes) == 0) {
        ADD_FAILURE() << "QueryWorkingSetEx falló con el error " << GetLastError();
        return 0;
    }
    return static_cast<std::size_t>(std::ranges::count_if(
        pages, [](const auto &page) { return page.VirtualAttributes.Valid != 0; }));
}

bool is_mapped(std::byte *data, std::size_t size) {
    MEMORY_BASIC_INFORMATION info{};
    return VirtualQuery(data, &info, sizeof(info)) != 0 && info.State == MEM_COMMIT &&
           info.RegionSize >= size;
}

// Uno por uno, y no con GetProcessHandleCount: Wine 9 no la implementa, y siempre da 0. Un handle
// es un múltiplo de 4, y Windows reparte primero los más chicos: un proceso de tests no pasa de
// unos cientos.
std::ptrdiff_t open_descriptors() {
    constexpr std::uintptr_t last_handle = 0x4000;
    std::ptrdiff_t count = 0;
    for (std::uintptr_t value = 4; value <= last_handle; value += 4) {
        DWORD flags = 0;
        // Un HANDLE es un número guardado en un void *, no una dirección.
        // NOLINTNEXTLINE(performance-no-int-to-ptr)
        if (GetHandleInformation(reinterpret_cast<HANDLE>(value), &flags) != 0) {
            ++count;
        }
    }
    return count;
}

// _putenv_s y no SetEnvironmentVariable: esa no cambia la copia que lee getenv().
bool set_env(const char *name, const char *value) { return _putenv_s(name, value) == 0; }

// Para el UCRT, una variable vacía es una que no existe.
bool unset_env(const char *name) { return _putenv_s(name, "") == 0; }

bool prepare_display() { return true; }

bool resize_window(std::uint32_t width, std::uint32_t height) {
    // La primera ventana visible de este hilo: los tests abren una sola.
    HWND window = nullptr;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND each, LPARAM found) -> BOOL {
            if (IsWindowVisible(each) == 0) {
                return TRUE;
            }
            // EnumThreadWindows solo deja pasar un entero: es la dirección de `window`.
            // NOLINTNEXTLINE(performance-no-int-to-ptr)
            *reinterpret_cast<HWND *>(found) = each;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&window));
    if (window == nullptr) {
        return false;
    }

    // Windows mide la ventana con su borde, y el swapchain, sin él.
    RECT outer{.left = 0,
               .top = 0,
               .right = static_cast<LONG>(width),
               .bottom = static_cast<LONG>(height)};
    const auto style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_STYLE));
    const auto extended_style = static_cast<DWORD>(GetWindowLongPtrW(window, GWL_EXSTYLE));
    if (AdjustWindowRectEx(&outer, style, FALSE, extended_style) == 0 ||
        SetWindowPos(window, nullptr, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE) == 0) {
        return false;
    }

    // Windows puede achicarla para que entre en la pantalla.
    RECT inner{};
    return GetClientRect(window, &inner) != 0 && std::cmp_equal(inner.right, width) &&
           std::cmp_equal(inner.bottom, height);
}

} // namespace mz::test
