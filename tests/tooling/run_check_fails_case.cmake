# Prueba que un chequeo de tools/ci/ sale con error, y por el motivo esperado, al correrlo
# sobre un archivo.
#
# Se llama con `cmake -DSCRIPT=<script> -DFILE=<archivo> -DEXPECT=<regex>
# -P run_check_fails_case.cmake`. Con -DPRESET=<preset>, el script lo recibe antes del
# archivo, como zones.sh.
#
# Comprueba el código de salida y el mensaje. Con PASS_REGULAR_EXPRESSION, CTest ignora el
# código de salida, y un script que imprime el error y sale con 0 pasaría.

execute_process(
    COMMAND bash ${SCRIPT} ${PRESET} ${FILE}
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output
    RESULT_VARIABLE result
)
message("${output}")
if(result EQUAL 0)
    message(FATAL_ERROR "El chequeo tenía que fallar y salió con 0.")
endif()
if(NOT output MATCHES "${EXPECT}")
    message(FATAL_ERROR "El chequeo falló, pero no por el motivo esperado: ${EXPECT}")
endif()
