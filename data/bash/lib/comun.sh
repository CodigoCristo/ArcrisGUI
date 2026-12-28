# ================================================================================================
# lib/comun.sh — Colores, mensajes, rutas y control de errores
# ================================================================================================
# Solo define funciones y variables; no hace nada al cargarse.
# Lo carga install.sh antes que cualquier otro archivo.

# ------------------------------------------------------------------------------------------------
# Colores
# ------------------------------------------------------------------------------------------------
RED='\033[0;31m'
BOLD_RED='\033[1;31m'
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m' # No Color

# ------------------------------------------------------------------------------------------------
# Rutas
# ------------------------------------------------------------------------------------------------
# ARCRIS_DIR      carpeta de estos scripts (data/bash). La define install.sh.
# ARCRIS_CONFIG   archivos que se copian al sistema instalado (btrfs, i3, mango, xmonad…)
# ARCRIS_DATOS    configuración general del programa (pacman.conf, bashrc, sudoers, zshrc)
# ARCRIS_FONDO    fondo de pantalla que se copia al sistema instalado: el del LiveCD
#                 de Arcris y, si no existe (LiveCD oficial de Arch), el que viene
#                 con el programa en data/img
ARCRIS_CONFIG="${ARCRIS_CONFIG:-$ARCRIS_DIR/config}"
ARCRIS_DATOS="${ARCRIS_DATOS:-$(dirname "$ARCRIS_DIR")/config}"
if [ -z "${ARCRIS_FONDO:-}" ]; then
    ARCRIS_FONDO="/home/arcris/.config/xfce4/backgroundarch.jpg"
    [ -f "$ARCRIS_FONDO" ] || ARCRIS_FONDO="$(dirname "$ARCRIS_DIR")/img/backgroundarch.jpg"
fi

# ------------------------------------------------------------------------------------------------
# Mensajes
# ------------------------------------------------------------------------------------------------

# Título de sección: "| texto |" y una línea debajo.
titulo() {
    echo ""
    echo -e "${GREEN}| $* |${NC}"
    printf '%*s\n' "${COLUMNS:-$(tput cols 2>/dev/null || echo 80)}" '' | tr ' ' _
    echo ""
}

info()  { echo -e "${CYAN}$*${NC}"; }
ok()    { echo -e "${GREEN}✓ $*${NC}"; }
aviso() { echo -e "${YELLOW}⚠ $*${NC}"; }
error() { echo -e "${RED}✗ $*${NC}"; }

# Pausa para que dé tiempo a leer. Dura ARCRIS_PAUSA segundos (0 por defecto: sin pausa).
# Las esperas que SÍ hacen falta (dar tiempo al kernel tras particionar) usan sleep directamente.
pausa() {
    local segundos="${ARCRIS_PAUSA:-0}"
    if [ "$segundos" != "0" ]; then
        sleep "$segundos"
    fi
}

# ------------------------------------------------------------------------------------------------
# Control de errores
# ------------------------------------------------------------------------------------------------

# Detiene la instalación con un mensaje claro.
# No usar dentro de $( ... ): ahí solo terminaría esa subshell.
fatal() {
    echo ""
    echo -e "${BOLD_RED}✗ ERROR: $*${NC}"
    echo -e "${BOLD_RED}  La instalación se ha detenido.${NC}"
    exit 1
}

# Ejecuta una orden imprescindible; si falla, detiene la instalación.
#   esencial mkfs.ext4 -F /dev/sda2
#   esencial install_pacstrap_with_retry "base"
esencial() {
    "$@" || fatal "Falló un paso imprescindible: $*"
}

# Ejecuta una orden dentro del sistema instalado.
#   en_chroot "systemctl enable NetworkManager"
en_chroot() {
    chroot /mnt /bin/bash -c "$1"
}

# Activa un servicio en el sistema instalado; si falla, avisa y lo apunta.
activar_servicio() {
    local servicio="$1"
    if en_chroot "systemctl enable $servicio"; then
        ok "Servicio activado: $servicio"
    else
        error "No se pudo activar el servicio: $servicio"
        _apuntar_fallido "servicio $servicio (systemctl enable)"
        return 1
    fi
}

# Copia el fondo de pantalla del LiveCD al sistema instalado.
#   copiar_fondo                → /usr/share/pixmaps/backgroundarch.jpg
#   copiar_fondo otro-nombre    → /usr/share/pixmaps/otro-nombre
copiar_fondo() {
    local nombre="${1:-backgroundarch.jpg}"
    if [ -f "$ARCRIS_FONDO" ]; then
        mkdir -p /mnt/usr/share/pixmaps
        cp "$ARCRIS_FONDO" "/mnt/usr/share/pixmaps/$nombre"
    else
        aviso "No se encontró el fondo de pantalla: $ARCRIS_FONDO"
    fi
}

# Da al usuario la propiedad de algo dentro de su home (ruta relativa a su home).
#   propietario_usuario .config
propietario_usuario() {
    en_chroot "chown -R $USER:$USER /home/$USER/$1"
}

# Resolución de la pantalla en píxeles. Imprime "ancho alto" (la mayor, si hay
# varias). Si no se puede saber no imprime nada y devuelve 1.
# La usan los temas que dependen del tamaño: el menú de arranque y Ly.
pantalla_tamano() {
    local archivo tam ancho alto mejor_ancho=0 mejor_alto=0

    for archivo in /sys/class/graphics/fb*/virtual_size; do
        [ -r "$archivo" ] || continue
        tam=$(cat "$archivo" 2>/dev/null) || continue
        ancho="${tam%,*}"
        alto="${tam#*,}"
        if [[ "$ancho" =~ ^[0-9]+$ && "$alto" =~ ^[0-9]+$ ]] && [ "$alto" -gt "$mejor_alto" ]; then
            mejor_ancho="$ancho"
            mejor_alto="$alto"
        fi
    done

    [ "$mejor_alto" -gt 0 ] && echo "$mejor_ancho $mejor_alto"
}
