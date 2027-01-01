# Prueba tools/cd/install-cmake.sh sin red: copia el script a un repo falso, con su propio
# tools/cd/cmake-version, y sirve un tarball falso desde un mirror local (file://). Lo que
# comparte con el instalador de Blender (la caché, el marcador, la carpeta temporal) lo prueba
# run_blender_case.cmake.
#
# Se llama con `cmake -DTOOLS_DIR=<tools/> -DWORK_DIR=<carpeta> -DMODE=<caso>
# -P run_install_cmake_case.cmake`. Los casos:
#
#   installs     escribe la ruta de la carpeta instalada, y la segunda corrida usa la caché.
#   bad_sha256   el pin tiene otro sha256: falla y no deja nada.

set(version 4.4.4)
set(name cmake-${version}-linux-x86_64)
set(cache ${WORK_DIR}/cache)
set(install_dir ${cache}/cmake-${version})
set(mirror ${WORK_DIR}/mirror/v${version})

file(REMOVE_RECURSE ${WORK_DIR})
file(COPY ${TOOLS_DIR}/cd/install-cmake.sh DESTINATION ${WORK_DIR}/tools/cd)
file(COPY ${TOOLS_DIR}/ci/pinned-tarball.sh DESTINATION ${WORK_DIR}/tools/ci)

file(WRITE ${WORK_DIR}/payload/${name}/bin/cmake "#!/usr/bin/env bash\necho falso\n")
file(CHMOD ${WORK_DIR}/payload/${name}/bin/cmake
    PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE)
file(MAKE_DIRECTORY ${mirror})
file(ARCHIVE_CREATE OUTPUT ${mirror}/${name}.tar.gz PATHS ${name} FORMAT gnutar COMPRESSION GZip
    WORKING_DIRECTORY ${WORK_DIR}/payload)
file(SHA256 ${mirror}/${name}.tar.gz sha256)
if(MODE STREQUAL "bad_sha256")
    string(REPEAT "0" 64 sha256)
endif()
file(WRITE ${WORK_DIR}/tools/cd/cmake-version "version=${version}\nsha256=${sha256}\n")

function(install)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env
            MZ_TOOLS_DIR=${cache} MZ_CMAKE_MIRROR=file://${WORK_DIR}/mirror
            bash ${WORK_DIR}/tools/cd/install-cmake.sh
        OUTPUT_VARIABLE stdout
        ERROR_VARIABLE stderr
        RESULT_VARIABLE result
    )
    set(stdout "${stdout}" PARENT_SCOPE)
    set(stderr "${stderr}" PARENT_SCOPE)
    set(result "${result}" PARENT_SCOPE)
endfunction()

if(MODE STREQUAL "bad_sha256")
    install()
    if(result EQUAL 0 OR EXISTS ${install_dir})
        message(FATAL_ERROR "La instalación pasó, o dejó algo, con un sha256 distinto.")
    endif()
    message("${stderr}")
    return()
endif()

foreach(run IN ITEMS primera segunda)
    install()
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "La ${run} corrida falló:\n${stderr}")
    endif()
    # stdout es solo la carpeta: build.sh la monta tal cual.
    if(NOT stdout STREQUAL "${install_dir}\n" OR NOT EXISTS ${install_dir}/bin/cmake)
        message(FATAL_ERROR "La ${run} corrida escribió '${stdout}'.")
    endif()
    # Sin el tarball, la segunda solo puede salir de la caché.
    file(REMOVE ${mirror}/${name}.tar.gz)
endforeach()
