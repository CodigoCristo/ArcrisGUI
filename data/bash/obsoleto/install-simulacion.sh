#!/bin/bash
#
# SIMULACIÓN DE INSTALACIÓN — NO TOCA EL DISCO NI INSTALA NADA.
#
# Sirve para probar la pantalla de instalación de ArcrisGUI: recorre una serie
# de pasos, en cada uno muestra las variables guardadas en variables.sh y
# espera STEP_SECONDS segundos.
#
# El instalador real está guardado en "install (Copiar).sh".
#
# ── Protocolo de progreso con la interfaz ───────────────────────────────────
# ArcrisGUI pasa en ARCRIS_PROGRESS_FILE la ruta de un archivo donde el script
# va añadiendo líneas; la interfaz las lee para pintar la lista de pasos:
#
#   STEPS|título 1|título 2|...   lista completa de pasos (una vez, al inicio)
#   STEP|n                        empieza el paso n (1 = el primero); los
#                                 anteriores se dan por terminados
#   DONE                          todos los pasos han terminado
#
# Si la variable no está definida (script lanzado a mano), no se escribe nada.

export LANG=C
export LC_ALL=C

# Importar variables de configuración
source "$(dirname "$0")/variables.sh"

# Segundos que dura cada paso (se puede acortar para pruebas rápidas:
# ARCRIS_STEP_SECONDS=3 bash install.sh)
STEP_SECONDS="${ARCRIS_STEP_SECONDS:-30}"

# Colores
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
BOLD='\033[1m'
NC='\033[0m'

# ── Progreso ────────────────────────────────────────────────────────────────

arcris_progress() {
    [ -n "$ARCRIS_PROGRESS_FILE" ] && printf '%s\n' "$1" >> "$ARCRIS_PROGRESS_FILE"
}

STEP_TITLES=(
    "Comprobando el sistema"
    "Configurando el sistema local"
    "Preparando el disco"
    "Creando el usuario"
    "Instalando el entorno de escritorio"
    "Instalando kernel y drivers"
    "Instalando bootloader, shell y herramientas"
    "Configurando repositorios"
    "Instalando aplicaciones"
    "Finalizando la instalación"
)
TOTAL_STEPS=${#STEP_TITLES[@]}

arcris_announce_steps() {
    local IFS='|'
    arcris_progress "STEPS|${STEP_TITLES[*]}"
}

# begin_step N: anuncia el paso N a la interfaz y lo titula en el registro
begin_step() {
    local n=$1
    arcris_progress "STEP|$n"
    echo ""
    echo -e "${GREEN}${BOLD}| Paso $n de $TOTAL_STEPS: ${STEP_TITLES[$((n - 1))]} |${NC}"
    printf '%*s\n' "${COLUMNS:-60}" '' | tr ' ' '_'
    echo ""
}

# Espera lo que dura un paso, avisando en el registro cada 5 segundos
wait_step() {
    local remaining=$STEP_SECONDS
    echo ""
    while [ "$remaining" -gt 0 ]; do
        echo -e "${YELLOW}  (simulación) quedan ${remaining}s de este paso...${NC}"
        local chunk=$(( remaining < 5 ? remaining : 5 ))
        sleep "$chunk"
        remaining=$(( remaining - chunk ))
    done
}

# ── Mostrar variables ───────────────────────────────────────────────────────

# Las contraseñas y claves de cifrado no se escriben en el registro
is_secret() {
    case "$1" in
        *PASSWORD*|*PASS*|*_KEY|*_KEYS) return 0 ;;
        *) return 1 ;;
    esac
}

# show_var NOMBRE: muestra una variable, sea escalar o array
show_var() {
    local name=$1

    if ! declare -p "$name" >/dev/null 2>&1; then
        echo -e "  ${CYAN}${name}${NC} = (sin definir)"
        return
    fi

    if [[ "$(declare -p "$name")" == "declare -a"* ]]; then
        local -n array_ref="$name"
        if [ "${#array_ref[@]}" -eq 0 ]; then
            echo -e "  ${CYAN}${name}${NC} = ( )"
            return
        fi
        echo -e "  ${CYAN}${name}${NC} = ("
        local item
        for item in "${array_ref[@]}"; do
            if is_secret "$name"; then
                [ -n "$item" ] && echo "      ********" || echo "      (vacía)"
            else
                echo "      $item"
            fi
        done
        echo "  )"
        return
    fi

    local value="${!name}"
    if is_secret "$name"; then
        [ -n "$value" ] && value="********" || value="(vacía)"
    fi
    echo -e "  ${CYAN}${name}${NC} = ${value}"
}

show_vars() {
    local name
    for name in "$@"; do
        show_var "$name"
    done
}

# Nombres de todas las variables definidas en variables.sh, en su orden
all_variable_names() {
    grep -oE '^[A-Za-z_][A-Za-z0-9_]*=' "$(dirname "$0")/variables.sh" | tr -d '=' | awk '!seen[$0]++'
}

# ── Pasos ───────────────────────────────────────────────────────────────────

echo -e "${GREEN}${BOLD}=== SIMULACIÓN de instalación de Arcris ===${NC}"
echo -e "${YELLOW}No se modifica el disco ni se instala ningún paquete.${NC}"
echo -e "Cada paso dura ${STEP_SECONDS} segundos."

arcris_announce_steps

begin_step 1
if [ -d /sys/firmware/efi ]; then
    echo "  Firmware detectado: UEFI"
else
    echo "  Firmware detectado: BIOS"
fi
echo "  Memoria RAM: $(awk '/MemTotal/ {printf "%d MiB", $2/1024}' /proc/meminfo)"
echo "  Variables guardadas: $(all_variable_names | wc -l)"
wait_step

begin_step 2
show_vars KEYBOARD_LAYOUT KEYMAP_TTY TIMEZONE LOCALE
wait_step

begin_step 3
show_vars SELECTED_DISK PARTITION_MODE FILESYSTEM_TYPE HOME_PARTITION ROOT_SIZE \
          SWAP_TYPE SWAP_CUSTOM_SIZE ENCRYPTION ENCRYPTION_KEY
if [ "$PARTITION_MODE" = "manual" ]; then
    echo ""
    echo "  Particionado manual:"
    show_vars MANUAL_TABLE_TYPE MANUAL_DISK_SIZE_MIB MANUAL_REPARTITION \
              MANUAL_DELETE_PARTITIONS MANUAL_PARTITIONS MANUAL_PARTITION_KEYS \
              MANUAL_VG_NAME MANUAL_LVS MANUAL_LV_KEYS
fi
wait_step

begin_step 4
show_vars USER HOSTNAME PASSWORD_USER PASSWORD_ROOT
wait_step

begin_step 5
show_vars INSTALLATION_TYPE DESKTOP_ENVIRONMENT WINDOW_MANAGER
wait_step

begin_step 6
show_vars SELECTED_KERNEL DRIVER_VIDEO DRIVER_AUDIO DRIVER_WIFI DRIVER_BLUETOOTH
wait_step

begin_step 7
show_vars BOOTLOADER SYSTEM_SHELL DISPLAY_MANAGER INSTALL_YAY INSTALL_PARU INSTALL_FLATPAK
wait_step

begin_step 8
show_vars REPOS_CHAOTIC_AUR REPOS_ARCHLINUXCN REPOS_CACHYOS REPOS_MIRROR_MODE REPOS_MIRROR_CUSTOM
wait_step

begin_step 9
show_vars ESSENTIAL_APPS_ENABLED FILESYSTEMS_ENABLED COMPRESSION_ENABLED VIDEO_CODECS_ENABLED \
          UTILITIES_ENABLED UTILITIES_APPS EXTRA_PROGRAMS
wait_step

begin_step 10
echo "  Todas las variables guardadas en variables.sh:"
echo ""
while read -r name; do
    show_var "$name"
done < <(all_variable_names)
wait_step

arcris_progress "DONE"

echo ""
echo -e "${GREEN}${BOLD}=== Simulación terminada: no se ha instalado nada ===${NC}"
exit 0
