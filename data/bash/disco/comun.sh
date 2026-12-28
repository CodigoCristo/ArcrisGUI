# ================================================================================================
# disco/comun.sh — Funciones de disco que comparten el particionado automático y el manual
# ================================================================================================
# Solo define funciones y variables; no hace nada al cargarse.
#
# REGLA: aquí todo se mide en MiB. Lo que el programa guarda en GB (ROOT_SIZE,
# SWAP_CUSTOM_SIZE) se convierte a MiB en cuanto se lee.
#
# ------------------------------------------------------------------------------------------------
# RESULTADO DEL PARTICIONADO
# ------------------------------------------------------------------------------------------------
# disco/automatico.sh y disco/manual.sh dejan rellenas estas variables. El resto del
# instalador (paquetes, mkinitcpio, gestor de arranque, crypttab) solo mira aquí:
# no necesita saber si el particionado fue automático o manual.
#
#   FIRMWARE_TYPE         UEFI | BIOS
#   ROOT_FS               ext4 | btrfs | xfs            sistema de archivos de /
#   ROOT_SUBVOLUMEN       "@" si / es un subvolumen btrfs; vacío si no
#   ESP_MONTAJE           /boot | /boot/efi             dónde queda montada la partición EFI
#                                                       dentro del sistema instalado (vacío en BIOS)
#   FS_EN_USO             lista de sistemas de archivos usados: "ext4 fat32 swap ..."
#   USA_LVM               true | false
#   USA_CIFRADO           true | false
#   CRYPT_ROOT_UUID       UUID del contenedor LUKS que hay que abrir para llegar a /
#                         (vacío si / no está cifrada)
#   CRYPT_ROOT_NOMBRE     nombre con el que se abre (/dev/mapper/NOMBRE)
#   CRYPT_ROOT_SOBRE_LVM  true si ese contenedor LUKS está dentro de un volumen lógico
#                         (el initramfs debe activar LVM antes de descifrar)
#   ROOT_DISPOSITIVO      valor de root= para el kernel cuando / está cifrada
#                         (/dev/vg0/root, /dev/mapper/cryptroot…); vacío = usar UUID
#   SWAP_RESUME           dispositivo para resume= (vacío si no hay)
#   SWAP_SIZE_MIB         tamaño de la swap en disco, en MiB (0 = sin swap en disco)
#   CRYPTTAB_LINEAS       líneas para /etc/crypttab
disco_reiniciar_resultado() {
    ROOT_FS=""
    ROOT_SUBVOLUMEN=""
    ESP_MONTAJE=""
    FS_EN_USO=""
    USA_LVM=false
    USA_CIFRADO=false
    CRYPT_ROOT_UUID=""
    CRYPT_ROOT_NOMBRE=""
    CRYPT_ROOT_SOBRE_LVM=false
    ROOT_DISPOSITIVO=""
    SWAP_RESUME=""
    SWAP_SIZE_MIB=0
    CRYPTTAB_LINEAS=()
}

# Opciones de montaje de btrfs (las mismas en todo el instalador)
BTRFS_OPCIONES="noatime,compress=zstd,space_cache=v2"

# ------------------------------------------------------------------------------------------------
# Detección
# ------------------------------------------------------------------------------------------------

# Función para detectar tipo de firmware
detect_firmware() {
    if [ -d /sys/firmware/efi ]; then
        echo "UEFI"
    else
        echo "BIOS"
    fi
}

# Nombre de una partición a partir del disco y su número.
# Los discos cuyo nombre termina en número (nvme0n1, mmcblk0, loop0) llevan una
# "p" delante del número de partición: /dev/nvme0n1p2, /dev/mmcblk0p2.
get_partition_name() {
    local disk="$1"
    local partition_number="$2"

    if [[ "$disk" =~ [0-9]$ ]]; then
        echo "${disk}p${partition_number}"
    else
        echo "${disk}${partition_number}"
    fi
}

# ¿Existe este dispositivo de bloque?
es_dispositivo_bloque() {
    [ -b "$1" ]
}

# Tamaño del disco elegido en MiB (hacia abajo). Devuelve 1 y nada si no se puede leer.
disco_tamano_mib() {
    local bytes
    bytes=$(blockdev --getsize64 "$SELECTED_DISK" 2>/dev/null)
    if ! [[ "$bytes" =~ ^[0-9]+$ ]]; then
        # Dentro de $( ) fatal solo cerraría la subshell: se devuelve vacío y quien llama decide
        return 1
    fi
    echo $(( bytes / 1024 / 1024 ))
}

# Añade un sistema de archivos a FS_EN_USO sin repetirlo.
fs_apuntar() {
    local fs="$1"
    case " $FS_EN_USO " in
        *" $fs "*) ;;
        *) FS_EN_USO="${FS_EN_USO:+$FS_EN_USO }$fs" ;;
    esac
}

# ¿Se usa este sistema de archivos?   if fs_en_uso btrfs; then …
fs_en_uso() {
    case " $FS_EN_USO " in
        *" $1 "*) return 0 ;;
        *) return 1 ;;
    esac
}

# ------------------------------------------------------------------------------------------------
# Liberar el disco
# ------------------------------------------------------------------------------------------------

# Libera el disco elegido: desmonta lo que tenga montado, apaga su swap y cierra
# los volúmenes LVM y LUKS que cuelguen de él.
# Se ejecuta siempre antes de particionar (haya o no particiones montadas), para
# que repetir la instalación después de un fallo funcione, y al terminar la
# instalación para dejar el disco listo para reiniciar.
liberar_disco() {
    info "Liberando el disco: $SELECTED_DISK"

    # Todo lo que cuelga del disco: particiones, LUKS abiertos y volúmenes LVM.
    # lsblk lista primero el padre; con tac se recorre de lo más profundo al disco.
    local dispositivos
    dispositivos=$(lsblk -lnpo NAME,TYPE "$SELECTED_DISK" 2>/dev/null | tac)

    if [ -z "$dispositivos" ]; then
        fatal "No se pudo leer el disco $SELECTED_DISK"
    fi

    local dev tipo destino

    # Seguridad: el disco elegido no puede ser el medio desde el que corre el LiveCD
    while read -r dev tipo; do
        [ -n "$dev" ] || continue
        while read -r destino; do
            case "$destino" in
                /|/run/archiso*)
                    fatal "El disco $SELECTED_DISK contiene el sistema live ($dev montado en $destino). Elige otro disco."
                    ;;
            esac
        done < <(findmnt -rn -S "$dev" -o TARGET 2>/dev/null)
    done <<< "$dispositivos"

    # Lo que haya montado en /mnt (un intento anterior o la instalación recién terminada)
    if mountpoint -q /mnt; then
        info "Desmontando /mnt..."
        umount -R /mnt 2>/dev/null || umount -Rl /mnt 2>/dev/null || true
    fi

    while read -r dev tipo; do
        [ -n "$dev" ] || continue

        # Desmontar cualquier punto de montaje que quede (el más profundo primero)
        while read -r destino; do
            [ -n "$destino" ] || continue
            info "Desmontando: $destino ($dev)"
            umount "$destino" 2>/dev/null || umount -l "$destino" 2>/dev/null || true
        done < <(findmnt -rn -S "$dev" -o TARGET 2>/dev/null | sort -r)

        # Apagar swap (no hace nada si el dispositivo no es swap activa)
        swapoff "$dev" 2>/dev/null || true

        case "$tipo" in
            lvm)
                info "Desactivando volumen LVM: $dev"
                lvchange -an "$dev" 2>/dev/null || dmsetup remove "$dev" 2>/dev/null || true
                ;;
            crypt)
                info "Cerrando dispositivo LUKS: $dev"
                cryptsetup close "$(basename "$dev")" 2>/dev/null || dmsetup remove "$dev" 2>/dev/null || true
                ;;
        esac
    done <<< "$dispositivos"

    udevadm settle --timeout=10 2>/dev/null || true

    ok "Disco liberado: $SELECTED_DISK"
}

# Borra por completo la tabla de particiones y las firmas del disco.
disco_borrar_todo() {
    info "Limpiando disco completamente..."

    # Borrar las firmas (LUKS, LVM, sistemas de archivos) de las particiones que
    # existan: si no, al crear una partición nueva en el mismo sitio el sistema
    # puede reconocer y activar restos de una instalación anterior.
    local particion_vieja
    for particion_vieja in $(lsblk -lnpo NAME "$SELECTED_DISK" 2>/dev/null | tail -n +2); do
        wipefs -af "$particion_vieja" 2>/dev/null || true
    done

    sgdisk --zap-all "$SELECTED_DISK"
    sleep 2
    partprobe "$SELECTED_DISK"
    wipefs -af "$SELECTED_DISK"
    sync
    sleep 2
    udevadm settle --timeout=10
}

# Hace que el kernel vuelva a leer la tabla de particiones y espera a que
# aparezcan los dispositivos.
disco_releer_tabla() {
    partprobe "$SELECTED_DISK"
    sleep 3
    udevadm settle --timeout=10
}

# ------------------------------------------------------------------------------------------------
# Formateo
# ------------------------------------------------------------------------------------------------

# formatear <sistema> <dispositivo> [etiqueta]
# sistema: ext4 | btrfs | xfs | fat32 | ntfs | swap
# Detiene la instalación si el formateo falla.
formatear() {
    local fs="$1"
    local dev="$2"
    local etiqueta="${3:-}"
    local opciones=()

    case "$fs" in
        "ext4")
            [ -n "$etiqueta" ] && opciones=(-L "$etiqueta")
            info "Formateando $dev como EXT4..."
            esencial mkfs.ext4 -F "${opciones[@]}" "$dev"
            ;;
        "btrfs")
            [ -n "$etiqueta" ] && opciones=(-L "$etiqueta")
            info "Formateando $dev como BTRFS..."
            esencial mkfs.btrfs -f "${opciones[@]}" "$dev"
            ;;
        "xfs")
            [ -n "$etiqueta" ] && opciones=(-L "${etiqueta:0:12}")
            info "Formateando $dev como XFS..."
            esencial mkfs.xfs -f "${opciones[@]}" "$dev"
            ;;
        "fat32")
            # Las etiquetas FAT van en mayúsculas y con 11 caracteres como máximo
            if [ -n "$etiqueta" ]; then
                etiqueta="${etiqueta^^}"
                opciones=(-n "${etiqueta:0:11}")
            fi
            info "Formateando $dev como FAT32..."
            esencial mkfs.fat -F32 -v "${opciones[@]}" "$dev"
            ;;
        "ntfs")
            [ -n "$etiqueta" ] && opciones=(-L "$etiqueta")
            info "Formateando $dev como NTFS..."
            esencial mkfs.ntfs -f "${opciones[@]}" "$dev"
            ;;
        "swap")
            [ -n "$etiqueta" ] && opciones=(-L "$etiqueta")
            info "Formateando $dev como swap..."
            esencial mkswap "${opciones[@]}" "$dev"
            ;;
        *)
            fatal "Sistema de archivos no reconocido para formatear: '$fs' ($dev)"
            ;;
    esac
    sleep 2
}

# ------------------------------------------------------------------------------------------------
# Cifrado LUKS
# ------------------------------------------------------------------------------------------------

# luks_crear <dispositivo> <nombre> <clave>
# Cifra el dispositivo y lo abre como /dev/mapper/<nombre>.
# La clave pasa por un archivo temporal en la memoria del LiveCD (más fiable que
# una tubería) que se borra enseguida.
luks_crear() {
    local dev="$1"
    local nombre="$2"
    local clave="$3"
    local archivo_clave="/tmp/arcris_luks_clave"

    if [ -z "$clave" ]; then
        fatal "No hay clave de cifrado para $dev"
    fi

    titulo "Configurando LUKS en $dev"

    wipefs -af "$dev" 2>/dev/null || true
    dd if=/dev/zero of="$dev" bs=1M count=10 2>/dev/null || true
    sync
    sleep 2

    ( umask 077; printf '%s' "$clave" > "$archivo_clave" )

    if ! cryptsetup luksFormat --batch-mode --key-file "$archivo_clave" "$dev"; then
        rm -f "$archivo_clave"
        fatal "Falló luksFormat en $dev"
    fi
    if ! cryptsetup open --key-file "$archivo_clave" "$dev" "$nombre"; then
        rm -f "$archivo_clave"
        fatal "Falló cryptsetup open en $dev"
    fi
    rm -f "$archivo_clave"

    sync
    udevadm settle --timeout=10
    ok "LUKS abierto: /dev/mapper/$nombre"
}

# UUID de un dispositivo (cabecera LUKS, sistema de archivos…). Vacío si no tiene.
uuid_de() {
    blkid -s UUID -o value "$1" 2>/dev/null
}

# ------------------------------------------------------------------------------------------------
# Swap
# ------------------------------------------------------------------------------------------------

# Calcula SWAP_SIZE_MIB según SWAP_TYPE y la RAM del equipo.
# Deja SWAP_SIZE_MIB=0 si es zram o ninguna (sin partición en disco).
calcular_swap() {
    local ram_mib
    ram_mib=$(awk '/MemTotal/ {printf "%d", $2/1024}' /proc/meminfo)

    # Redondear al GB superior si fracción >= 512MB y RAM total >= 3584MB (3.5G)
    local ram_remainder=$(( ram_mib % 1024 ))
    local ram_gb=$(( ram_mib / 1024 ))
    if [ "$ram_mib" -ge 3584 ] && [ "$ram_remainder" -ge 512 ]; then
        ram_mib=$(( (ram_gb + 1) * 1024 ))
    fi

    case "$SWAP_TYPE" in
        "zram")
            SWAP_SIZE_MIB=0
            info "  • Swap: zram (sin partición en disco, RAM=${ram_mib}MiB)"
            ;;
        "half")
            SWAP_SIZE_MIB=$(( ram_mib / 2 ))
            info "  • Swap: mitad de RAM = ${SWAP_SIZE_MIB}MiB"
            ;;
        "equal")
            SWAP_SIZE_MIB=$ram_mib
            info "  • Swap: igual a RAM = ${SWAP_SIZE_MIB}MiB"
            ;;
        "custom")
            # SWAP_CUSTOM_SIZE llega en GB
            SWAP_SIZE_MIB=$(( SWAP_CUSTOM_SIZE * 1024 ))
            info "  • Swap: custom = ${SWAP_SIZE_MIB}MiB"
            ;;
        "none")
            SWAP_SIZE_MIB=0
            info "  • Swap: ninguna (sin zram ni partición)"
            ;;
        *)
            SWAP_SIZE_MIB=0
            aviso "  • Swap: tipo desconocido '$SWAP_TYPE', sin swap"
            ;;
    esac
}

# Activa una partición o volumen de swap ya formateado.
activar_swap() {
    local swap_dev="$1"

    info "Verificando swap antes de activar..."
    udevadm settle --timeout=10

    if ! blkid "$swap_dev" | grep -q "TYPE=\"swap\""; then
        aviso "swap no detectada en $swap_dev, reformateando..."
        esencial mkswap "$swap_dev"
        sleep 2
    fi
    esencial swapon "$swap_dev"
    ok "Swap activada: $swap_dev"
}
