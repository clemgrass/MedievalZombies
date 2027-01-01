# GoogleTest, para los tests.
#
# Dos fuentes, y una opción para elegir, como con SDL3:
#
#   - el paquete del sistema (por defecto): find_package, sin descargar nada;
#   - una copia con versión fijada (MZ_VENDOR_GTEST=ON): FetchContent baja el tarball de la
#     versión de abajo, comprueba su hash y la compila junto al proyecto. Es la que usan los
#     builds de la CD, cuyas imágenes no traen esta versión.
#
# Las dos dejan el mismo target, GTest::gtest. Solo lo piden los tests: un build con
# BUILD_TESTING=OFF no lo busca.

include_guard(GLOBAL)

option(MZ_VENDOR_GTEST "Compilar GoogleTest desde una copia con versión fijada, no la del sistema"
    OFF)

if(MZ_VENDOR_GTEST)
    include(FetchContent)

    # La misma versión que el snapshot del Arch Linux Archive de la CI (tools/ci/archive-date).
    set(MZ_GTEST_VERSION 1.18.0)

    block()
        set(BUILD_GMOCK OFF)
        set(INSTALL_GTEST OFF)

        FetchContent_Declare(googletest
            URL https://github.com/google/googletest/releases/download/v${MZ_GTEST_VERSION}/googletest-${MZ_GTEST_VERSION}.tar.gz
            URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            # Sus headers entran como headers del sistema: nuestros warnings no los revisan.
            SYSTEM
        )
        FetchContent_MakeAvailable(googletest)
    endblock()
else()
    # 1.18: la primera versión con --gtest_fail_if_no_test_selected (mz_add_regression_test).
    find_package(GTest 1.18 REQUIRED)
endif()
