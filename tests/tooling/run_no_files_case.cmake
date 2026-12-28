# Prueba que un chequeo de tools/ci/ que saca su lista de archivos de git falla cuando no
# tiene nada que revisar: un chequeo que no miró ningún archivo no puede salir en verde.
#
# Se llama con `cmake -DSCRIPT=<format.sh|cpp-subset.sh> -DWORK_DIR=<carpeta>
# -DMODE=<git_fails|empty_repo> -DEXPECT=<regex> -P run_no_files_case.cmake`.
#
#   git_fails:  git no puede leer el repo, porque GIT_DIR apunta a una carpeta que no existe.
#   empty_repo: git funciona, pero el repo no tiene ningún archivo versionado.
#
# Comprueba el código de salida y el mensaje. Con PASS_REGULAR_EXPRESSION no alcanza: CTest
# ignora entonces el código de salida, y un script que imprime el error y sale con 0 pasaría.

file(REMOVE_RECURSE ${WORK_DIR})
# El script calcula la raíz del repo desde su propia ubicación: tools/ci/.
file(COPY ${SCRIPT} DESTINATION ${WORK_DIR}/tools/ci)
cmake_path(GET SCRIPT FILENAME script_name)

if(MODE STREQUAL "git_fails")
    set(git_dir GIT_DIR=${WORK_DIR}/no_existe)
elseif(MODE STREQUAL "empty_repo")
    set(git_dir --unset=GIT_DIR)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E env ${git_dir} git init -q ${WORK_DIR}
        COMMAND_ERROR_IS_FATAL ANY
    )
else()
    message(FATAL_ERROR "MODE desconocido: ${MODE}")
endif()

# LC_ALL=C: el mensaje de git no depende del idioma de la máquina.
execute_process(
    COMMAND ${CMAKE_COMMAND} -E env ${git_dir} LC_ALL=C
        bash ${WORK_DIR}/tools/ci/${script_name}
    WORKING_DIRECTORY ${WORK_DIR}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)
message("${output}")
if(result EQUAL 0)
    message(FATAL_ERROR "El chequeo no revisó ningún archivo y salió con 0.")
endif()
if(NOT output MATCHES "${EXPECT}")
    message(FATAL_ERROR "El chequeo falló, pero no por el motivo esperado: ${EXPECT}")
endif()
