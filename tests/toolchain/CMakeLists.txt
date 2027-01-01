# Tests de la infraestructura de tests: que un death test atrape un abort, que los
# sanitizers del preset estén de verdad encendidos y que cada ejecutable lleve su soporte
# (las supresiones de LSan). Si alguien los apaga sin querer, estos tests se ponen en rojo.
set(sources abort_test.cpp)
if(MZ_SANITIZE)
    list(APPEND sources ubsan_test.cpp)
    if(MZ_SANITIZE_ADDRESS)
        list(APPEND sources asan_test.cpp sanitizer_support_test.cpp)
    endif()
endif()

mz_add_test_suite(toolchain SOURCES ${sources})

if(MZ_SANITIZE AND MZ_SANITIZE_ADDRESS)
    target_compile_definitions(tests_toolchain PRIVATE
        MZ_LSAN_SUPPRESSIONS_FILE="${MZ_LSAN_SUPPRESSIONS_FILE}")
endif()
