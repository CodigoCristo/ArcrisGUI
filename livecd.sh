#!/bin/bash
# ================================================================================================
# livecd.sh — Abre el instalador Arcris desde un LiveCD de Arch Linux
# ================================================================================================
# Instala solo lo necesario para compilar y abrir el programa, descarga la rama
# oficial ("main"), compila y lo abre.
#
# Uso, desde el LiveCD y como root:
#
#   curl -fsSL https://raw.githubusercontent.com/CodigoCristo/ArcrisGUI/main/livecd.sh | bash
#
# o, con el repositorio ya descargado:   ./livecd.sh
#
# Variables opcionales:
#   ARCRIS_RAMA      rama a descargar (main, la oficial)
#   ARCRIS_CARPETA   dónde descargarla (/root/ArcrisGUI)
#   ARCRIS_INTENTOS  veces que se reintenta una descarga que falla (10)
#   ARCRIS_CURSOR    tamaño del puntero del ratón: 24, 30, 36, 48, 72 o 96 (48)
#
# La máquina virtual necesita unos 4GB de RAM: en un LiveCD todo lo que se
# instala vive en la memoria.

set -u

ARCRIS_REPO="${ARCRIS_REPO:-https://github.com/CodigoCristo/ArcrisGUI.git}"
ARCRIS_RAMA="${ARCRIS_RAMA:-main}"
ARCRIS_CARPETA="${ARCRIS_CARPETA:-/root/ArcrisGUI}"
ARCRIS_CURSOR="${ARCRIS_CURSOR:-48}"

# ── Paquetes ───────────────────────────────────────────────────────────────────
# El programa es GTK4 + libadwaita puro: no usa Qt, GTK3 ni ningún visor externo
# (el visor de teclado va dentro del propio instalador).
# Lo demás que usa el instalador (pacstrap, parted, cryptsetup, lvm2, sudo,
# lspci, lsusb, curl…) ya viene en el LiveCD de Arch.
PAQUETES=(
    # Para compilar
    gcc pkgconf meson ninja git
    # El programa: las bibliotecas que pide src/meson.build
    gtk4 libadwaita        # interfaz
    vte4                   # terminal del registro de la instalación
    libsoup3               # zona horaria e idioma por internet
    udisks2                # lista de discos y particiones
    libxkbcommon           # visor de teclado (xkbcommon + xkbregistry); ya lo trae GTK4
    pcre2                  # buscador del registro de la instalación; ya lo trae GLib
    # Lo que el programa necesita al ejecutarse
    xorg-setxkbmap         # aplica al momento el teclado elegido
    noto-fonts-emoji       # emojis del registro de la instalación (📦 🔄 ✅…)
    ttf-dejavu             # letras de las distribuciones de teclado no latinas (árabe,
                           # hebreo, griego…) en el visor de teclado
    # El instalador (data/bash)
    reflector              # elige los mirrors más rápidos
    unzip                  # descomprime la configuración de i3 y Mango
    ntfs-3g                # mkfs.ntfs: formatear una partición NTFS en el particionado manual
)

# Solo si el LiveCD no tiene entorno gráfico (el ISO oficial de Arch no lo trae):
# sin él no hay dónde abrir la ventana.
PAQUETES_GRAFICO=(
    xorg-server xorg-xinit xf86-input-libinput
    openbox                # gestor de ventanas: coloca, centra y deja mover y maximizar
    picom                  # compositor: sin él no hay esquinas redondeadas, sombras
                           # ni menús con su forma (se ven como rectángulos planos)
    xorg-xsetroot          # puntero normal también fuera de las ventanas
    mesa                   # OpenGL
)

ROJO='\033[1;31m'; VERDE='\033[0;32m'; CIAN='\033[0;36m'; NORMAL='\033[0m'
paso()  { echo ""; echo -e "${VERDE}==> $*${NORMAL}"; }
info()  { echo -e "${CIAN}    $*${NORMAL}"; }
fatal() { echo ""; echo -e "${ROJO}✗ ERROR: $*${NORMAL}" >&2; exit 1; }

[ "$EUID" -eq 0 ] || fatal "Hay que ejecutarlo como root (en el LiveCD de Arch ya lo eres)"
command -v pacman >/dev/null 2>&1 || fatal "Este script es para un LiveCD de Arch Linux"
# ── Reintentos ─────────────────────────────────────────────────────────────────
# Con un Wi-Fi que se corta a ratos, una descarga puede fallar a medias. Nada de
# lo que hace este script con la red se da por perdido al primer fallo:
#
#   reintentar "qué se está haciendo" orden argumentos…
#
# SIN INTERNET no hay límite: se queda esperando el tiempo que haga falta. Mira
# si ha vuelto cada 5 segundos, así que un corte de 15 o 30 segundos se retoma
# casi al momento; cada minuto recuerda en pantalla que sigue esperando. Un
# fallo ocurrido mientras no había red no cuenta como intento.
#
# CON INTERNET, si la orden falla se repite a los 5 segundos, hasta
# ARCRIS_INTENTOS veces (10). Ese límite es para los fallos que no son de red
# (un paquete que no existe, falta de memoria): repetirlos sin fin dejaría el
# script dando vueltas para siempre.
#
# pacman y git continúan lo que ya tenían descargado: un reintento no empieza
# de cero.
ARCRIS_INTENTOS="${ARCRIS_INTENTOS:-10}"

hay_internet() { curl -fsS --max-time 10 -o /dev/null https://archlinux.org 2>/dev/null; }

# Espera, sin límite, a que haya internet. No dice nada si ya lo hay.
esperar_internet() {
    hay_internet && return 0
    local segundos=0
    info "Sin conexión a internet: esperando a que vuelva (se comprueba cada 5 segundos)…"
    until hay_internet; do
        sleep 5
        segundos=$((segundos + 5))
        if [ $((segundos % 60)) -eq 0 ]; then
            info "Sigue sin conexión ($((segundos / 60)) min). Con Wi-Fi: iwctl · Para salir: Ctrl+C"
        fi
    done
    info "Conexión restablecida: se continúa"
}

reintentar() {
    local que="$1"; shift
    local intento=1
    while :; do
        esperar_internet
        "$@" && return 0
        # ¿Falló porque se cortó la red? Entonces no cuenta: se espera y se repite
        if ! hay_internet; then
            info "Se cortó la conexión: $que"
            continue
        fi
        [ "$intento" -lt "$ARCRIS_INTENTOS" ] || return 1
        info "Falló: $que (intento $intento de $ARCRIS_INTENTOS). Se reintenta en 5 segundos…"
        intento=$((intento + 1))
        sleep 5
    done
}

# git deja de esperar una descarga que lleva 30 segundos casi parada (menos de
# 1 KB/s): así un corte de red acaba en fallo, y el fallo en reintento.
git_red() { git -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=30 "$@"; }

# Al empezar no se espera sin fin: si nunca hubo conexión, lo que hace falta es
# que la configures (con Wi-Fi, iwctl), y para eso necesitas la consola libre.
# Se da un minuto por si el Wi-Fi solo estaba en uno de sus cortes.
if ! hay_internet; then
    info "Sin conexión a internet: se espera hasta 1 minuto por si vuelve…"
    for _ in 1 2 3 4 5 6 7 8 9 10 11 12; do
        sleep 5
        hay_internet && break
    done
    hay_internet || fatal "No hay conexión a internet. Con WiFi usa: iwctl"
fi

# ── 1. Espacio de trabajo ──────────────────────────────────────────────────────
# El ISO de Arch guarda lo que se instala en memoria y solo reserva 256MiB.
if mountpoint -q /run/archiso/cowspace 2>/dev/null; then
    RAM_MIB=$(awk '/MemTotal/ {printf "%d", $2/1024}' /proc/meminfo)
    COW_MIB=$(( RAM_MIB * 70 / 100 ))
    [ "$COW_MIB" -gt 4096 ] && COW_MIB=4096
    [ "$COW_MIB" -ge 2000 ] || fatal "La máquina solo tiene ${RAM_MIB}MiB de memoria: dale al menos 4GB"
    paso "Ampliando el espacio de trabajo del LiveCD a ${COW_MIB}MiB"
    mount -o "remount,size=${COW_MIB}M" /run/archiso/cowspace || fatal "No se pudo ampliar el espacio de trabajo"
fi

# ── 2. Dependencias ────────────────────────────────────────────────────────────
HAY_GRAFICO=false
if [ -n "${WAYLAND_DISPLAY:-}" ] || [ -n "${DISPLAY:-}" ]; then
    HAY_GRAFICO=true
else
    PAQUETES+=("${PAQUETES_GRAFICO[@]}")
fi

paso "Instalando dependencias"
reintentar "actualizar la lista de paquetes" pacman -Sy --noconfirm archlinux-keyring \
    || fatal "No se pudo actualizar la lista de paquetes"

# Mirrors más rápidos, antes de descargar lo demás: reflector prueba los 4
# mirrors actualizados más recientemente y los ordena por velocidad real desde
# tu conexión. El ISO de Arch ya lo trae. Es una mejora, no un requisito: tras
# 3 intentos fallidos se sigue con los mirrors que ya había.
paso "Eligiendo los mirrors más rápidos"
command -v reflector >/dev/null 2>&1 \
    || reintentar "instalar reflector" pacman -S --noconfirm --needed reflector
if command -v reflector >/dev/null 2>&1 \
   && ARCRIS_INTENTOS=3 reintentar "elegir los mirrors más rápidos" \
        reflector --latest 4 --protocol https --sort rate --save /etc/pacman.d/mirrorlist; then
    info "Mirrors elegidos:"
    grep '^Server' /etc/pacman.d/mirrorlist | sed 's/^/      /'
    # La lista de paquetes se vuelve a pedir, ahora a los mirrors nuevos
    reintentar "actualizar la lista de paquetes" pacman -Syy --noconfirm \
        || fatal "No se pudo actualizar la lista de paquetes"
else
    info "reflector no pudo: se sigue con los mirrors que ya tenía el LiveCD"
fi

paso "Instalando el resto de dependencias"
reintentar "instalar las dependencias" pacman -S --noconfirm --needed "${PAQUETES[@]}" \
    || fatal "No se pudieron instalar las dependencias"
pacman -Scc --noconfirm >/dev/null 2>&1 || true     # liberar la memoria de las descargas

# ── 3. Código ──────────────────────────────────────────────────────────────────
# Si este script está dentro del repositorio, se usa esa carpeta tal como está.
AQUI=""
if [ -n "${BASH_SOURCE[0]:-}" ] && [ -f "${BASH_SOURCE[0]}" ]; then
    AQUI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
fi

if [ -n "$AQUI" ] && [ -f "$AQUI/meson.build" ] && [ -f "$AQUI/data/bash/install.sh" ]; then
    ARCRIS_CARPETA="$AQUI"
    paso "Usando el código de $ARCRIS_CARPETA"
elif [ -d "$ARCRIS_CARPETA/.git" ]; then
    paso "Actualizando $ARCRIS_CARPETA (rama $ARCRIS_RAMA)"
    reintentar "descargar la rama $ARCRIS_RAMA" git_red -C "$ARCRIS_CARPETA" fetch --depth 1 origin "$ARCRIS_RAMA" \
        && git -C "$ARCRIS_CARPETA" checkout -q -B "$ARCRIS_RAMA" FETCH_HEAD \
        || fatal "No se pudo actualizar la rama $ARCRIS_RAMA"
else
    paso "Descargando Arcris (rama $ARCRIS_RAMA)"
    reintentar "descargar Arcris" git_red clone --depth 1 --branch "$ARCRIS_RAMA" "$ARCRIS_REPO" "$ARCRIS_CARPETA" \
        || fatal "No se pudo descargar la rama $ARCRIS_RAMA"
fi

cd "$ARCRIS_CARPETA" || fatal "No se puede entrar en $ARCRIS_CARPETA"
[ -f data/bash/lib/comun.sh ] || fatal "La rama $ARCRIS_RAMA no tiene el instalador nuevo (falta data/bash/lib)"

# ── 4. Compilar ────────────────────────────────────────────────────────────────
paso "Compilando"
[ -f build/build.ninja ] || { rm -rf build; meson setup build || fatal "meson setup falló"; }
ninja -C build || fatal "La compilación falló"

# ── 5. Abrir ───────────────────────────────────────────────────────────────────
# Hay que lanzarlo desde la raíz del repositorio: ahí busca data/bash/install.sh.
paso "Abriendo el instalador"
# ARCRIS_ACTUALIZABLE=1 le dice al programa que puede actualizarse solo: si en
# GitHub hay una versión más nueva que la que se acaba de compilar (por ejemplo
# al volver a abrirlo otro día sin reiniciar), la descarga, la compila y se
# reinicia con ella. Abierto a mano, sin esta variable, no lo ofrece.
export ARCRIS_ACTUALIZABLE=1
if [ "$HAY_GRAFICO" = true ]; then
    ./build/src/arcris
else
    # Configuración de openbox para el instalador, a partir de la que trae:
    #   - tema oscuro (Onyx) para las barras de título; el de serie es azul claro
    #   - sin menú de escritorio: se quita lo que abren el clic derecho y el clic
    #     central sobre el fondo (el menú «Applications» y la lista de ventanas)
    #   - un solo escritorio: con los cuatro de serie, girar la rueda sobre el
    #     fondo cambiaba de escritorio y el instalador desaparecía de la vista
    OPENBOX_RC="$(mktemp /tmp/arcris-openbox.XXXXXX)"
    if [ -f /etc/xdg/openbox/rc.xml ]; then
        awk -v tema="$([ -d /usr/share/themes/Onyx/openbox-3 ] && echo Onyx)" '
            /<context name="Root">/ { en_raiz = 1 }
            en_raiz                 { if (/<\/context>/) en_raiz = 0; next }
            /<theme>/               { en_tema = 1 }
            en_tema && tema != "" && !hecho && /<name>/ {
                sub(/<name>[^<]*<\/name>/, "<name>" tema "</name>"); hecho = 1
            }
            /<desktops>/            { en_escritorios = 1 }
            /<\/desktops>/          { en_escritorios = 0 }
            en_escritorios          { sub(/<number>[0-9]+<\/number>/, "<number>1</number>") }
            { print }' /etc/xdg/openbox/rc.xml > "$OPENBOX_RC"
    fi

    XINITRC="$(mktemp /tmp/arcris-xinitrc.XXXXXX)"
    cat > "$XINITRC" << EOF
#!/bin/sh
# Puntero del ratón: tema Adwaita y un tamaño que se vea bien
export XCURSOR_THEME=Adwaita
export XCURSOR_SIZE=$ARCRIS_CURSOR
xsetroot -cursor_name left_ptr

# Gestor de ventanas: sin él las ventanas salen en la esquina y no se pueden
# mover ni maximizar.
if [ -s "$OPENBOX_RC" ]; then
    openbox --config-file "$OPENBOX_RC" &
else
    openbox &
fi
# Compositor por software (xrender): funciona en cualquier máquina virtual.
# Sin archivo de configuración: ni sombras ni animaciones propias, solo la
# transparencia que GTK necesita para dibujar ventanas y menús redondeados.
picom --config /dev/null --backend xrender >/dev/null 2>&1 &
sleep 1
# openbox no reserva sitio para la sombra de las ventanas de GTK: quedaría
# recortada, como una mancha oscura en cada esquina redondeada. Sin sombra el
# borde cierra limpio.
export ARCRIS_SIN_SOMBRA=1
cd "$ARCRIS_CARPETA" && ./build/src/arcris
EOF
    chmod +x "$XINITRC"
    startx "$XINITRC" -- :0 "vt${XDG_VTNR:-1}"
    rm -f "$XINITRC" "$OPENBOX_RC"
fi

info "Registro de la instalación: $HOME/install.log"
info "Para volver a abrirlo: cd $ARCRIS_CARPETA && ./livecd.sh"
