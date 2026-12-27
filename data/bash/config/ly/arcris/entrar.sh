#!/bin/sh
# Tema de Arcris para Ly. Ly lo ejecuta al iniciar una sesión (login_cmd), con
# la orden de la sesión como argumentos.
#
# Devuelve la consola a sus 16 colores de siempre: los del tema son solo para
# la pantalla de inicio, y una sesión de consola se vería rara con ellos.
#
# Generado por tools/ly-tema/generar.py: no editar a mano.

if [ "$TERM" = "linux" ] && [ -t 1 ]; then
    printf '\033]R'
fi
exec "$@"
