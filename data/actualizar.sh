#!/bin/bash
# ================================================================================================
# actualizar.sh — Descarga y compila la última versión de Arcris
# ================================================================================================
# Este guion NO se instala en ningún sitio: va guardado DENTRO del programa
# (data/gresource.xml). Cuando el instalador ve que en GitHub hay una versión
# más nueva que la suya y el usuario acepta actualizar, lo saca de sí mismo y
# lo ejecuta (src/page1.c). Así la actualización no depende de ningún archivo
# del sistema ni de ninguna carpeta del repositorio.
#
#   actualizar.sh REPOSITORIO CARPETA
#
#   REPOSITORIO   dirección de git de Arcris
#   CARPETA       dónde se guardan las versiones descargadas
#                 (~/.local/share/arcris-actualizado)
#
# Qué hace:
#   1. descarga la rama principal del repositorio ENTERA: programa, scripts de
#      instalación, imágenes, .zip de configuración… todo lo que haya;
#   2. la compila con meson y ninja;
#   3. apunta el enlace CARPETA/actual a la versión nueva.
#
# El instalador se reinicia entonces desde CARPETA/actual. Como el programa
# busca sus datos (data/bash, data/config…) en la carpeta desde la que se lanza,
# la versión nueva usa SUS scripts y SUS archivos: nunca se mezclan dos versiones.
#
# No hace falta ser root ni tocar el sistema: todo queda dentro de CARPETA.
# Lo único que el repositorio debe conservar para que esto funcione es que se
# compile con meson desde la raíz y que el ejecutable se llame «arcris».
#
# Sale con 0 solo si la versión nueva quedó lista. Con cualquier otro resultado
# el instalador avisa y sigue con la versión que tiene. Lo que hizo queda
# apuntado en CARPETA/actualizacion.log.

set -u

REPOSITORIO="${1:?falta la dirección del repositorio}"
CARPETA="${2:?falta la carpeta de las versiones}"

mkdir -p "$CARPETA" || exit 1
exec > "$CARPETA/actualizacion.log" 2>&1 < /dev/null

fatal() { echo "✗ $*"; exit 1; }

for programa in git meson ninja cc; do
    command -v "$programa" >/dev/null 2>&1 || fatal "falta '$programa' para compilar Arcris"
done

# ── 1. Limpiar ─────────────────────────────────────────────────────────────────
# Se conserva solo la versión a la que apunta «actual» (puede ser la que está
# abierta ahora mismo); intentos a medias y versiones más viejas se borran.
ACTUAL="$(readlink "$CARPETA/actual" 2>/dev/null || true)"
for vieja in "$CARPETA"/*/; do
    [ -d "$vieja" ] || continue
    [ -L "${vieja%/}" ] && continue              # el propio enlace «actual»
    nombre="$(basename "$vieja")"
    [ "$nombre" = "$ACTUAL" ] || rm -rf "${CARPETA:?}/$nombre"
done

# ── 2. Descargar ───────────────────────────────────────────────────────────────
# Solo el último commit (--depth 1): sin historial, la descarga es pequeña.
echo "==> Descargando $REPOSITORIO"
#
# Con una red inestable la descarga puede cortarse a medias: se repite hasta
# INTENTOS veces, con 5 segundos de pausa. git abandona una descarga que lleva
# 30 segundos casi parada (menos de 1 KB/s), para que un corte no la deje
# colgada sin fallar.
DESCARGA="$CARPETA/descarga"
INTENTOS=5
intento=1
until GIT_TERMINAL_PROMPT=0 git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 \
        clone --depth 1 "$REPOSITORIO" "$DESCARGA"; do
    [ "$intento" -lt "$INTENTOS" ] || fatal "no se pudo descargar el repositorio tras $INTENTOS intentos"
    echo "⚠ Falló la descarga (intento $intento de $INTENTOS): se reintenta en 5 segundos"
    intento=$((intento + 1))
    rm -rf "$DESCARGA"
    sleep 5
done

[ -f "$DESCARGA/meson.build" ] && [ -f "$DESCARGA/data/bash/install.sh" ] \
    || fatal "lo descargado no parece Arcris (falta meson.build o data/bash/install.sh)"

# Cada versión vive en una carpeta con el nombre de su commit
COMMIT="$(git -C "$DESCARGA" rev-parse HEAD)" || fatal "no se pudo leer el commit descargado"
NUEVA="$CARPETA/$COMMIT"
if [ "$COMMIT" = "$ACTUAL" ]; then
    # Ya estaba descargada y compilada: no hay nada que hacer
    rm -rf "$DESCARGA"
    echo "==> La versión $COMMIT ya estaba lista"
    exit 0
fi
# Se le da su nombre ANTES de compilar: meson apunta rutas completas
mv "$DESCARGA" "$NUEVA" || fatal "no se pudo preparar $NUEVA"

# ── 3. Compilar ────────────────────────────────────────────────────────────────
echo "==> Compilando $COMMIT"
meson setup --buildtype=release "$NUEVA/build" "$NUEVA" || fatal "meson setup falló"
ninja -C "$NUEVA/build" || fatal "la compilación falló"
[ -x "$NUEVA/build/src/arcris" ] || fatal "la compilación no dejó build/src/arcris"

# Lo que solo servía para compilar se borra (historial de git y archivos
# intermedios): en una ISO arrancada todo esto ocupa memoria, no disco.
rm -rf "$NUEVA/.git"
find "$NUEVA/build" -type f ! -path "$NUEVA/build/src/arcris" -delete
find "$NUEVA/build" -type d -empty -delete

# ── 4. Activar ─────────────────────────────────────────────────────────────────
# El cambio de enlace es lo último: si algo falló antes, «actual» sigue
# apuntando a la versión anterior, que está entera.
ln -sfn "$COMMIT" "$CARPETA/actual" || fatal "no se pudo activar la versión nueva"
echo "==> Arcris $COMMIT listo en $CARPETA/actual"
