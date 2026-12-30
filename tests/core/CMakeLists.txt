mz_add_test_suite(core
    SOURCES
        core_test.cpp
        assert_test.cpp
        assert_ndebug_test.cpp
        handle_test.cpp
        result_test.cpp
        scalar_test.cpp
        vec_test.cpp
        mat_test.cpp
        projection_test.cpp
        plane_test.cpp
        quat_test.cpp
        region_test.cpp
        arena_test.cpp
        scratch_test.cpp
        fixed_vector_test.cpp
        event_queue_test.cpp
        pool_test.cpp
        entity_test.cpp
        component_table_test.cpp
        world_test.cpp
        query_test.cpp
        state_hash_test.cpp
        transform_test.cpp
        fixed_timestep_test.cpp
        game_loop_test.cpp
        tlsf_index_test.cpp
        offset_allocator_test.cpp
        asset_format_test.cpp
        mesh_view_test.cpp
        package_format_test.cpp
        zone_off_test.cpp
        cvar_constant_test.cpp
        # Los tests se compilan en todos los presets, y no todos tienen la traza ni las CVars
        # editables.
        $<$<BOOL:${MZ_FUNCTION_TRACE}>:zone_trace_test.cpp>
        $<$<BOOL:${MZ_CVARS}>:cvar_test.cpp>
    DEPS engine_core
)

# El lado apagado de MZ_ASSERT, como en relwithdebinfo y release (ver el archivo).
set_source_files_properties(assert_ndebug_test.cpp PROPERTIES COMPILE_DEFINITIONS NDEBUG)

# El hash del estado no depende del nivel de optimización: la misma simulación, compilada en los
# cuatro, contra el mismo hash guardado. Corre en cada preset con tests, así que en la CI pasa
# por Clang y por GCC. Va sin sanitizers porque su instrumentación cambia lo que el optimizador
# puede hacer. Esa bandera va en el archivo y no en el target: tiene que quedar después de las de
# mz_sanitizers, que la pisarían.
#
# En coverage no van: no cubren nada nuevo, y las mismas funciones compiladas en otro nivel tienen
# otro mapa, que llvm-cov avisa que no puede juntar.
if(NOT MZ_COVERAGE)
    set_source_files_properties(state_hash_levels_test.cpp PROPERTIES
        COMPILE_OPTIONS -fno-sanitize=all)
    foreach(level IN ITEMS 0 1 2 3)
        mz_add_test_suite(state_hash_o${level}
            SOURCES state_hash_levels_test.cpp
            DEPS engine_core)
        target_compile_options(tests_state_hash_o${level} PRIVATE -O${level})
    endforeach()
endif()

# Los ejemplos de los diagramas de engine/core: el test los escribe en el build y los
# compara con la copia del repo, que solo lee (docs/diagramas/README.md).
target_compile_definitions(tests_core PRIVATE
    MZ_DIAGRAM_EXAMPLES_DIR="${CMAKE_CURRENT_BINARY_DIR}/diagramas"
    MZ_DIAGRAMS_DIR="${PROJECT_SOURCE_DIR}/docs/core/diagramas")
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/diagramas")
