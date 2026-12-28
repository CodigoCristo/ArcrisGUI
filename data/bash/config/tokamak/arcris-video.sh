# ================================================================================================
# arcris-video.sh — Vídeos (fondos de pantalla animados) en equipos sin decodificación AV1
# ================================================================================================
# Lo instala Arcris en /opt/tokamak/etc/xdg/plasma-workspace/env/. Plasma ejecuta los
# archivos de esa carpeta al iniciar sesión, antes de arrancar el escritorio, y las
# variables que exportan valen para toda la sesión. Al estar dentro de /opt/tokamak
# solo se lee en la sesión Tokamak.
#
# EL PROBLEMA
#   Tokamak deja poner un vídeo como fondo de pantalla. Los vídeos de hoy (los que se
#   bajan de YouTube, por ejemplo) suelen venir en formato AV1. Qt los abre con el
#   decodificador «av1» de FFmpeg, que SOLO funciona con la tarjeta gráfica; si la
#   gráfica no sabe AV1, no dibuja nada: el fondo se queda como estaba, sin avisar.
#   No saben AV1 las máquinas virtuales ni las gráficas anteriores a 2021 más o menos
#   (Intel antes de la 11.ª generación, AMD antes de las RX 6000, NVIDIA antes de las
#   RTX 30).
#
# LA SOLUCIÓN
#   Se pregunta a la gráfica (vainfo) si decodifica AV1. Si no, se le dice a Qt que
#   decodifique los vídeos con el procesador (QT_FFMPEG_DECODING_HW_DEVICE_TYPES vacío):
#   así usa libdav1d, que funciona en cualquier equipo. Cuesta algo de procesador
#   mientras el vídeo se ve; a cambio, cualquier vídeo funciona.
#   Si la gráfica sí sabe AV1 no se toca nada y todo se decodifica en ella.
#
# Para decidirlo a mano, define la variable antes (en ~/.config/plasma-workspace/env/):
#   export QT_FFMPEG_DECODING_HW_DEVICE_TYPES=,        siempre con el procesador
#   export QT_FFMPEG_DECODING_HW_DEVICE_TYPES=vaapi    siempre con la gráfica

if [ -z "${QT_FFMPEG_DECODING_HW_DEVICE_TYPES+definida}" ]; then
    if ! vainfo --display drm 2>/dev/null | grep -q 'VAProfileAV1.*VAEntrypointVLD'; then
        export QT_FFMPEG_DECODING_HW_DEVICE_TYPES=,
    fi
fi
