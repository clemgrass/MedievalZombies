#include "mz/platform/memory.h"

#include "windows_api.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace mz::platform {
namespace {

[[noreturn]] void fail_to_unmap(unsigned long error) {
    std::fprintf(stderr, "platform::unmap: VirtualFree falló (error %lu)\n", error);
    std::abort();
}

} // namespace

mapping map_populated(std::size_t size) {
    // MEM_RESERVE aparta las direcciones, y MEM_COMMIT hace que el sistema prometa la memoria:
    // si no le alcanza, falla aquí y no más tarde.
    void *data = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (data == nullptr) {
        return {};
    }
    // Prometida no es entregada: la RAM llega con el primer toque de cada página. Windows no
    // tiene un MAP_POPULATE, así que se tocan todas aquí. volatile: si no, el compilador puede
    // borrar escrituras que nadie lee.
    const std::size_t page = page_size();
    auto *bytes = static_cast<volatile std::byte *>(data);
    for (std::size_t i = 0; i < size; i += page) {
        bytes[i] = std::byte{0};
    }
    return {.m_data = static_cast<std::byte *>(data), .m_size = size};
}

void unmap(mapping block) {
    // VirtualFree redondea la dirección hacia abajo, a su página: una corrida unos bytes
    // liberaría el bloque entero sin avisar. Todo bloque de map_populated() empieza en una página.
    if (reinterpret_cast<std::uintptr_t>(block.m_data) % page_size() != 0) {
        fail_to_unmap(ERROR_INVALID_ADDRESS);
    }
    // Con MEM_RELEASE el tamaño es 0: se devuelve siempre todo lo que se reservó.
    if (VirtualFree(block.m_data, 0, MEM_RELEASE) == 0) {
        fail_to_unmap(GetLastError());
    }
}

std::size_t page_size() {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    return info.dwPageSize;
}

} // namespace mz::platform
