#!/bin/bash
# ================================================================================================
# install.sh — Instalador de Arcris (instala Arch Linux)
# ================================================================================================
# Este archivo solo decide EL ORDEN. Lo que hace cada fase está en pasos/.
#
#   variables.sh      lo que eligió el usuario (lo escribe el programa)
#   lib/              funciones generales: mensajes, reintentos, chroot, progreso
#   disco/            particionado: comun.sh, automatico.sh, manual.sh, btrfs.sh, fstab.sh
#   pasos/            las diez fases, en orden
#   arranque/         un gestor de arranque por archivo
#   drivers/          video, audio, wifi, bluetooth
#   escritorios/      un entorno de escritorio o gestor de ventanas por archivo
#   config/           archivos que se copian al sistema instalado
#   obsoleto/         código antiguo que ya no se usa
#
# Variables de entorno opcionales:
#   ARCRIS_PROGRESS_FILE   archivo donde se anota el avance (lo pone el programa)
#   ARCRIS_MAX_INTENTOS    reintentos por paquete (30)
#   ARCRIS_PAUSA           segundos de pausa entre secciones para poder leer (0)

export LANG=C
export LC_ALL=C

ARCRIS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ------------------------------------------------------------------------------------------------
# Privilegios de root
# ------------------------------------------------------------------------------------------------
if [ "$EUID" -ne 0 ]; then
    echo -e "\033[1;33mEste script requiere privilegios de root.\033[0m"
    echo -e "\033[0;36mEjecutando con sudo...\033[0m"
    echo ""
    # Las variables de entorno se pasan a mano porque sudo las descarta
    exec sudo env \
        "ARCRIS_PROGRESS_FILE=${ARCRIS_PROGRESS_FILE:-}" \
        "ARCRIS_MAX_INTENTOS=${ARCRIS_MAX_INTENTOS:-30}" \
        "ARCRIS_PAUSA=${ARCRIS_PAUSA:-0}" \
        "TERM=${TERM:-xterm-256color}" \
        bash "$ARCRIS_DIR/install.sh"
fi

# ------------------------------------------------------------------------------------------------
# Variables y funciones
# ------------------------------------------------------------------------------------------------
if [ ! -f "$ARCRIS_DIR/variables.sh" ]; then
    echo "ERROR: no existe $ARCRIS_DIR/variables.sh" >&2
    exit 1
fi
# shellcheck disable=SC1091
source "$ARCRIS_DIR/variables.sh"

# shellcheck disable=SC1091
{
    source "$ARCRIS_DIR/lib/comun.sh"
    source "$ARCRIS_DIR/lib/progreso.sh"
    source "$ARCRIS_DIR/lib/paquetes.sh"
    source "$ARCRIS_DIR/lib/chroot.sh"
    source "$ARCRIS_DIR/lib/teclado.sh"
    source "$ARCRIS_DIR/disco/comun.sh"
    source "$ARCRIS_DIR/disco/btrfs.sh"
    source "$ARCRIS_DIR/disco/fstab.sh"
}

# Pase lo que pase al salir: quitar el sudo temporal y avisar si hubo error
trap al_salir EXIT

# ------------------------------------------------------------------------------------------------
# Valores por defecto
# ------------------------------------------------------------------------------------------------
# El programa solo escribe algunas variables cuando el usuario pasa por su
# pantalla. Aquí se da un valor a las que puedan faltar.
: "${PARTITION_MODE:=auto}"
: "${FILESYSTEM_TYPE:=ext4}"
: "${HOME_PARTITION:=no}"
: "${ROOT_SIZE:=15}"
: "${SWAP_TYPE:=zram}"
: "${SWAP_CUSTOM_SIZE:=1}"
: "${ENCRYPTION:=false}"
: "${ENCRYPTION_KEY:=}"
: "${INSTALLATION_TYPE:=TERMINAL}"
: "${DESKTOP_ENVIRONMENT:=}"
: "${WINDOW_MANAGER:=}"
: "${SELECTED_KERNEL:=linux}"
: "${DRIVER_VIDEO:=Open Source}"
# El driver nvidia-340xx se retiró del instalador (el paquete de AUR ya no
# compila con los kernels actuales). Si un variables.sh antiguo aún lo pide,
# esas tarjetas van con el driver libre.
[[ "$DRIVER_VIDEO" == "nvidia-340xx-dkms" ]] && DRIVER_VIDEO="Open Source"
: "${DRIVER_AUDIO:=Alsa Audio}"
: "${DRIVER_WIFI:=Ninguno}"
: "${DRIVER_BLUETOOTH:=Ninguno}"
: "${BOOTLOADER:=grub}"
: "${SYSTEM_SHELL:=bash}"
: "${DISPLAY_MANAGER:=auto}"
: "${PLYMOUTH:=none}"
: "${INSTALL_YAY:=false}"
: "${INSTALL_PARU:=false}"
: "${INSTALL_FLATPAK:=false}"
: "${REPOS_CHAOTIC_AUR:=false}"
: "${REPOS_ARCHLINUXCN:=false}"
: "${REPOS_CACHYOS:=false}"
: "${REPOS_MIRROR_MODE:=auto}"
: "${REPOS_MIRROR_CUSTOM:=}"
: "${ESSENTIAL_APPS_ENABLED:=true}"
: "${FILESYSTEMS_ENABLED:=false}"
: "${COMPRESSION_ENABLED:=false}"
: "${VIDEO_CODECS_ENABLED:=false}"
: "${UTILITIES_ENABLED:=false}"
: "${PROGRAM_EXTRA:=false}"
: "${MANUAL_TABLE_TYPE:=}"
: "${MANUAL_REPARTITION:=}"
: "${MANUAL_VG_NAME:=}"
# Las listas se dejan vacías si no existen
[ -n "${UTILITIES_APPS+x}" ]            || UTILITIES_APPS=()
[ -n "${EXTRA_PROGRAMS+x}" ]            || EXTRA_PROGRAMS=()
[ -n "${MANUAL_PARTITIONS+x}" ]         || MANUAL_PARTITIONS=()
[ -n "${MANUAL_PARTITION_KEYS+x}" ]     || MANUAL_PARTITION_KEYS=()
[ -n "${MANUAL_DELETE_PARTITIONS+x}" ]  || MANUAL_DELETE_PARTITIONS=()
[ -n "${MANUAL_LVS+x}" ]                || MANUAL_LVS=()
[ -n "${MANUAL_LV_KEYS+x}" ]            || MANUAL_LV_KEYS=()

# ------------------------------------------------------------------------------------------------
# Comprobaciones antes de tocar nada
# ------------------------------------------------------------------------------------------------
[ -n "${SELECTED_DISK:-}" ]   || fatal "No se ha elegido ningún disco (SELECTED_DISK)"
[ -b "$SELECTED_DISK" ]       || fatal "El disco elegido no existe: $SELECTED_DISK"
[ -n "${USER:-}" ]            || fatal "Falta el nombre de usuario (USER)"
[ "$USER" != "root" ]         || fatal "El nombre de usuario no puede ser root"
[ -n "${PASSWORD_USER:-}" ]   || fatal "Falta la contraseña del usuario (PASSWORD_USER)"
[ -n "${HOSTNAME:-}" ]        || fatal "Falta el nombre del equipo (HOSTNAME)"
[ -n "${TIMEZONE:-}" ]        || fatal "Falta la zona horaria (TIMEZONE)"
[ -n "${LOCALE:-}" ]          || fatal "Falta el idioma del sistema (LOCALE)"
[ -n "${KEYBOARD_LAYOUT:-}" ] || fatal "Falta la distribución de teclado (KEYBOARD_LAYOUT)"
[ -n "${KEYMAP_TTY:-}" ]      || fatal "Falta el teclado de la terminal (KEYMAP_TTY)"
: "${PASSWORD_ROOT:=$PASSWORD_USER}"

# Tamaño mínimo del disco: 30GB
_disco_mib=$(disco_tamano_mib) || fatal "No se pudo leer el tamaño del disco $SELECTED_DISK"
if [ "$_disco_mib" -lt $(( 30 * 1024 )) ]; then
    fatal "Disco insuficiente: $SELECTED_DISK mide ${_disco_mib}MiB y el mínimo son 30GB ($(( 30 * 1024 ))MiB)"
fi
unset _disco_mib

FIRMWARE_TYPE=$(detect_firmware)

# ------------------------------------------------------------------------------------------------
# Instalación
# ------------------------------------------------------------------------------------------------
echo ""
echo -e "${CYAN}"
echo " █████╗ ██████╗  ██████╗██████╗ ██╗███████╗";
echo "██╔══██╗██╔══██╗██╔════╝██╔══██╗██║██╔════╝";
echo "███████║██████╔╝██║     ██████╔╝██║███████╗";
echo "██╔══██║██╔══██╗██║     ██╔══██╗██║╚════██║";
echo "██║  ██║██║  ██║╚██████╗██║  ██║██║███████║";
echo "╚═╝  ╚═╝╚═╝  ╚═╝ ╚═════╝╚═╝  ╚═╝╚═╝╚══════╝";
echo -e "${NC}"
info "Disco: $SELECTED_DISK | Firmware: $FIRMWARE_TYPE | Particionado: $PARTITION_MODE"

preparar_pasos
anunciar_pasos

# El número de cada paso sale de su orden en la lista: así un paso opcional
# (Plymouth) no descuadra los demás.
ARCRIS_NUMERO=0
paso() {
    ARCRIS_NUMERO=$(( ARCRIS_NUMERO + 1 ))
    ejecutar_paso "$ARCRIS_NUMERO" "$ARCRIS_DIR/$1"
}

paso pasos/01-livecd.sh
paso pasos/02-disco.sh
paso pasos/03-base.sh
paso pasos/04-sistema.sh
paso pasos/05-arranque.sh
paso pasos/06-drivers.sh
paso pasos/07-escritorio.sh
paso pasos/08-apps.sh
paso pasos/09-repos.sh
if [ "$PLYMOUTH" != "none" ]; then
    paso arranque/plymouth.sh
fi
paso pasos/10-final.sh

progreso_terminado

echo ""
echo -e "${GREEN}✓ Instalación de Arch Linux completada exitosamente!${NC}"
echo ""
# Resumen de lo que no se pudo instalar (queda a la vista en el registro)
mostrar_paquetes_fallidos || true
exit 0
