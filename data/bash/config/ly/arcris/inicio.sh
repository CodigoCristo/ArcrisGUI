#!/bin/sh
# Tema de Arcris para Ly. Ly lo ejecuta al arrancar (start_cmd) y al cerrar una
# sesión (logout_cmd), antes de dibujar.
#
# Pone en la consola de Linux los colores exactos de backgroundarch.jpg. La
# consola solo tiene 16 colores, pero deja cambiar cuáles son: aquí se cambian
# el fondo (casilla 0) y los cinco del dibujo, cada uno en su casilla normal y
# en la clara, porque la consola usa una para la letra y otra para el fondo.
# Las demás casillas se quedan como están.
#
# Generado por tools/ly-tema/generar.py: no editar a mano.

if [ "$TERM" = "linux" ] && [ -t 1 ]; then
    printf '\033]P021221d'   # fondo
    printf '\033]P1ec2424'   # rojo
    printf '\033]P3fcf41c'   # amarillo
    printf '\033]P44cacdc'   # claro
    printf '\033]P62494d4'   # azul
    printf '\033]P7ffffff'   # blanco
    printf '\033]P9ec2424'   # rojo
    printf '\033]Pbfcf41c'   # amarillo
    printf '\033]Pc4cacdc'   # claro
    printf '\033]Pe2494d4'   # azul
    printf '\033]Pfffffff'   # blanco
    clear    # para que el fondo de toda la pantalla tome el color nuevo
fi

# Lo que la persona tenga puesto en el archivo de inicio que trae Ly
if [ -x /etc/ly/startup.sh ]; then
    /etc/ly/startup.sh
fi
exit 0
