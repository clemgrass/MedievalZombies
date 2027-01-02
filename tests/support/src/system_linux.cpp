// Lo que los tests le preguntan a Linux. En Windows, system_windows.cpp.

#include "mz/test/environment.h"
#include "mz/test/files.h"
#include "mz/test/memory.h"

#include <gtest/gtest.h>

#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <vector>

namespace mz::test {

std::size_t page_size() { return static_cast<std::size_t>(sysconf(_SC_PAGESIZE)); }

std::size_t resident_pages(std::byte *data, std::size_t size) {
    // Un byte por página; el bit 0 dice si la página está en la RAM.
    std::vector<unsigned char> pages(page_count(size));
    if (mincore(data, size, pages.data()) != 0) {
        ADD_FAILURE() << "mincore falló con errno " << errno;
        return 0;
    }
    return static_cast<std::size_t>(
        std::ranges::count_if(pages, [](unsigned char page) { return (page & 1U) != 0; }));
}

// mincore falla con ENOMEM cuando alguna página del rango no está mapeada.
bool is_mapped(std::byte *data, std::size_t size) {
    std::vector<unsigned char> pages(page_count(size));
    if (mincore(data, size, pages.data()) == 0) {
        return true;
    }
    EXPECT_EQ(errno, ENOMEM) << "mincore falló por otra razón que un rango sin mapear";
    return false;
}

// Linux muestra un descriptor por entrada en /proc/self/fd. Cuenta también el de recorrer esa
// carpeta, siempre uno.
std::ptrdiff_t open_descriptors() {
    return std::distance(std::filesystem::directory_iterator{"/proc/self/fd"},
                         std::filesystem::directory_iterator{});
}

bool set_env(const char *name, const char *value) { return setenv(name, value, 1) == 0; }

bool unset_env(const char *name) { return unsetenv(name) == 0; }

bool prepare_display() {
    return set_env("VK_LOADER_DRIVERS_SELECT", "*lvp*") && set_env("SDL_VIDEO_DRIVER", "offscreen");
}

bool resize_window(std::uint32_t /*width*/, std::uint32_t /*height*/) { return true; }

} // namespace mz::test
