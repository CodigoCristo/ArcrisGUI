# ================================================================================================
# arranque/comun.sh — Funciones que comparten todos los gestores de arranque
# ================================================================================================
# Solo define funciones; no hace nada al cargarse.
#
# Usa el "resultado del particionado" (ver disco/comun.sh) y USA_ZRAM (paso 4):
# ningún gestor de arranque necesita saber si el particionado fue automático o manual.

# Parámetros del kernel que hay que AÑADIR a los que el gestor ya calcula solo.
# Sirve para GRUB, que averigua root= por su cuenta.
#   cryptdevice=… root=…   si la raíz está cifrada
#   resume=…               si hay swap para hibernar
#   zswap.enabled=0        si se usa zram (ArchWiki: no mezclar zswap con zram)
kernel_parametros_extra() {
    local p=""
    if [ -n "$CRYPT_ROOT_UUID" ]; then
        p="cryptdevice=UUID=${CRYPT_ROOT_UUID}:${CRYPT_ROOT_NOMBRE} root=${ROOT_DISPOSITIVO}"
    fi
    [ -n "$SWAP_RESUME" ] && p="${p:+$p }resume=$SWAP_RESUME"
    [ "${USA_ZRAM:-false}" = true ] && p="${p:+$p }zswap.enabled=0"
    echo "$p"
}

# Parámetros para la animación de arranque; vacío si no se eligió Plymouth.
# Solo dependen de lo elegido en el programa, así que el gestor de arranque
# puede pedirlos aunque Plymouth se instale en un paso posterior.
#   quiet splash             sin ellos Plymouth no se muestra
#   plymouth.use-simpledrm   con el driver propietario de NVIDIA, que no entra en
#                            el initramfs: usar la pantalla básica del firmware
kernel_parametros_plymouth() {
    [ "${PLYMOUTH:-none}" != "none" ] || return 0

    local p="quiet splash"
    case "${DRIVER_VIDEO:-}" in
        nvidia*) p="$p plymouth.use-simpledrm" ;;
    esac
    echo "$p"
}

# Línea de parámetros COMPLETA, para los gestores que no calculan nada
# (systemd-boot, rEFInd, Limine).
kernel_parametros_completos() {
    local p=""
    if [ -n "$CRYPT_ROOT_UUID" ]; then
        p="cryptdevice=UUID=${CRYPT_ROOT_UUID}:${CRYPT_ROOT_NOMBRE} root=${ROOT_DISPOSITIVO}"
    else
        p="root=UUID=$(findmnt -no UUID /mnt)"
    fi
    p="$p rw"
    [ -n "$ROOT_SUBVOLUMEN" ] && p="$p rootflags=subvol=$ROOT_SUBVOLUMEN"
    [ -n "$SWAP_RESUME" ] && p="$p resume=$SWAP_RESUME"
    [ "${USA_ZRAM:-false}" = true ] && p="$p zswap.enabled=0"
    p="$p loglevel=3"

    local plymouth
    plymouth=$(kernel_parametros_plymouth)
    echo "$p${plymouth:+ $plymouth}"
}

# ¿La instalación usa el disco entero? Entonces se puede escribir el cargador
# "por defecto" de la partición EFI (EFI/BOOT/BOOTX64.EFI) sin pisar el de otro sistema.
arranque_disco_entero() {
    [ "$PARTITION_MODE" = "auto" ] || [ "${MANUAL_REPARTITION:-}" = "full" ]
}

# ¿Se puede escribir EFI/BOOT/BOOTX64.EFI? Sí si el disco es entero para Arcris
# o si la partición EFI todavía no tiene ninguno.
arranque_puede_escribir_cargador_por_defecto() {
    if arranque_disco_entero; then
        return 0
    fi
    # FAT no distingue mayúsculas de minúsculas
    [ ! -e "/mnt$ESP_MONTAJE/EFI/BOOT/BOOTX64.EFI" ]
}

# Disco y número de partición de la partición EFI, para efibootmgr.
# Deja el resultado en ESP_DISCO (/dev/sda) y ESP_NUMERO (1). Devuelve 1 si no se puede.
arranque_localizar_esp() {
    local esp_dev padre
    esp_dev=$(findmnt -no SOURCE "/mnt$ESP_MONTAJE" 2>/dev/null)
    [ -n "$esp_dev" ] || return 1
    padre=$(lsblk -no PKNAME "$esp_dev" 2>/dev/null | head -1)
    [ -n "$padre" ] || return 1
    ESP_DISCO="/dev/$padre"
    ESP_NUMERO=$(cat "/sys/class/block/$(basename "$esp_dev")/partition" 2>/dev/null)
    [ -n "$ESP_NUMERO" ]
}

# Crea una entrada de arranque en la NVRAM del equipo si no existe una con esa etiqueta.
#   arranque_crear_entrada_uefi "Etiqueta" '\EFI\carpeta\archivo.efi'
arranque_crear_entrada_uefi() {
    local etiqueta="$1"
    local cargador="$2"

    if ! arranque_localizar_esp; then
        aviso "No se pudo localizar la partición EFI: no se crea la entrada «$etiqueta» en la NVRAM"
        return 1
    fi
    if efibootmgr 2>/dev/null | grep -qF "$etiqueta"; then
        info "Ya existe una entrada de arranque «$etiqueta»"
        return 0
    fi
    if efibootmgr --create --disk "$ESP_DISCO" --part "$ESP_NUMERO" --label "$etiqueta" --loader "$cargador" --unicode >/dev/null; then
        ok "Entrada de arranque «$etiqueta» creada en la NVRAM"
    else
        aviso "No se pudo crear la entrada «$etiqueta» en la NVRAM (el equipo arrancará con el cargador por defecto si existe)"
        return 1
    fi
}

# Resolución de la pantalla, para elegir el tamaño del tema del menú de arranque
# (GRUB y rEFInd no agrandan letras ni iconos con la resolución).
# Imprime "ancho alto" de la pantalla (la mayor, si hay varias). Si no se puede
# saber no imprime nada y devuelve 1.
arranque_pantalla() {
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

# Microcódigo de la CPU, si está instalado (va delante del initramfs).
# Imprime el nombre del archivo dentro de /boot, o nada.
arranque_microcodigo() {
    local archivo
    for archivo in intel-ucode.img amd-ucode.img; do
        if [ -f "/mnt/boot/$archivo" ]; then
            echo "$archivo"
            return 0
        fi
    done
    return 0
}
