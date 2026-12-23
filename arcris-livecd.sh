#!/bin/bash
# ================================================================================================
# arcris-livecd.sh — Abre el instalador Arcris desde un LiveCD de Arch Linux
# ================================================================================================
# Instala solo lo necesario para compilar y abrir el programa, descarga la rama
# "test", compila y lo abre.
#
# Uso, desde el LiveCD y como root:
#
#   curl -fsSL https://raw.githubusercontent.com/CodigoCristo/ArcrisGUI/test/arcris-livecd.sh | bash
#
# o, con el repositorio ya descargado:   ./arcris-livecd.sh
#
# Variables opcionales:
#   ARCRIS_RAMA      rama a descargar (test)
#   ARCRIS_CARPETA   dónde descargarla (/root/ArcrisGUI)
#   ARCRIS_CURSOR    tamaño del puntero del ratón: 24, 30, 36, 48, 72 o 96 (36)
#
# La máquina virtual necesita unos 4GB de RAM: en un LiveCD todo lo que se
# instala vive en la memoria.

set -u

ARCRIS_REPO="${ARCRIS_REPO:-https://github.com/CodigoCristo/ArcrisGUI.git}"
ARCRIS_RAMA="${ARCRIS_RAMA:-test}"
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
curl -fsS --max-time 15 -o /dev/null https://archlinux.org \
    || fatal "No hay conexión a internet. Con WiFi usa: iwctl"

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
pacman -Sy --noconfirm archlinux-keyring || fatal "No se pudo actualizar la lista de paquetes"
pacman -S --noconfirm --needed "${PAQUETES[@]}" || fatal "No se pudieron instalar las dependencias"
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
    git -C "$ARCRIS_CARPETA" fetch --depth 1 origin "$ARCRIS_RAMA" \
        && git -C "$ARCRIS_CARPETA" checkout -q -B "$ARCRIS_RAMA" FETCH_HEAD \
        || fatal "No se pudo actualizar la rama $ARCRIS_RAMA"
else
    paso "Descargando Arcris (rama $ARCRIS_RAMA)"
    git clone --depth 1 --branch "$ARCRIS_RAMA" "$ARCRIS_REPO" "$ARCRIS_CARPETA" \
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
info "Para volver a abrirlo: cd $ARCRIS_CARPETA && ./arcris-livecd.sh"
