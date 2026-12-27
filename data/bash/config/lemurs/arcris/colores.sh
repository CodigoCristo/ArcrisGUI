#!/bin/sh
# Tema de Arcris para Lemurs. Lo ejecuta el servicio de Lemurs justo antes de
# arrancarlo (/etc/systemd/system/lemurs.service.d/10-arcris-colores.conf).
#
# La consola de Linux solo tiene 16 colores, pero deja cambiar cuáles son. Los
# dos colores propios del tema no están entre ellos: Lemurs los pide en 24 bits
# y la consola los lleva a su casilla más parecida. Aquí se ponen esos dos
# colores exactos en esas dos casillas, solo en la consola de Lemurs:
#
#   casilla 0  (negro: el fondo)     → #21221D, el gris de backgroundarch.jpg
#   casilla 14 (cian claro: letras)  → #1793D1, el azul de Arch
#
# Las otras 14 casillas se quedan como están. Si esto falla o falta, Lemurs
# arranca igual, con negro y cian en lugar de esos dos colores.
#
# Para volver a los colores de siempre en una consola:  printf '\033]R'

if [ "$TERM" = "linux" ] && [ -t 1 ]; then
    printf '\033]P021221d'
    printf '\033]Pe1793d1'
fi
exit 0
