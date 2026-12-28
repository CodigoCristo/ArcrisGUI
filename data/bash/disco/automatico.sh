# ================================================================================================
# disco/automatico.sh — Particionado y formateado AUTOMÁTICO (usa el disco entero)
# ================================================================================================
# Solo define funciones; no hace nada al cargarse. Lo carga pasos/02-disco.sh
# cuando PARTITION_MODE="auto". Necesita disco/comun.sh y disco/btrfs.sh.
#
# Variables que lee (de variables.sh):
#   SELECTED_DISK       disco que se borra entero
#   FILESYSTEM_TYPE     ext4 | btrfs | xfs
#   HOME_PARTITION      no | subvolume (solo btrfs) | partition
#   ROOT_SIZE           tamaño de / en GB (solo si HOME_PARTITION=partition)
#   SWAP_TYPE           zram | half | equal | custom | none
#   SWAP_CUSTOM_SIZE    tamaño de la swap en GB (solo si SWAP_TYPE=custom)
#   ENCRYPTION          true | false     ENCRYPTION_KEY  clave de cifrado
#   BOOTLOADER          grub | refind | systemd-boot | limine
#
# Esquemas que crea (todo en MiB):
#   UEFI             [EFI 512 fat32 → /boot] [swap?] [raíz] [home?]
#   BIOS             [swap?] [raíz] [home?]
#   BIOS + Limine    [boot 512 fat32 → /boot] [swap?] [raíz] [home?]   (Limine solo lee FAT)
#   UEFI + cifrado   [EFI 512 fat32 → /boot] [LUKS → LVM vg0: swap?, root, home?]
#   BIOS + cifrado   [boot 512 → /boot] [LUKS → LVM vg0: swap?, root, home?]
#
# Disco de más de 2TiB en BIOS: una tabla MBR no llega más allá de 2TiB, así que
# se usa GPT con una partición «BIOS boot» de 1MiB delante (ahí guarda GRUB su
# arranque). El resto del esquema es el mismo.

# Tamaño de la partición de arranque (EFI o /boot), en MiB
AUTO_BOOT_MIB=512

# Una tabla MBR no puede direccionar más allá de 2TiB (en MiB)
AUTO_LIMITE_MBR_MIB=$(( 2 * 1024 * 1024 ))

# Comprueba, en MiB, que arranque + swap + raíz (+ home) caben en el disco.
# Se llama antes de borrar nada; si no cabe, detiene la instalación.
# $1 = MiB donde empiezan los datos (1 sin partición de arranque, 513 con ella)
_auto_validar_tamanos() {
    local inicio_mib="$1"
    # disco_mib lo deja calculado partition_auto

    # Margen para las cabeceras de LUKS y LVM
    local margen_mib=0
    [ "$ENCRYPTION" = "true" ] && margen_mib=64

    # Mínimos razonables para lo que ocupa "el resto del disco"
    local minimo_root_mib=8192
    local minimo_home_mib=1024

    local necesario_mib
    if [ "$HOME_PARTITION" = "partition" ]; then
        necesario_mib=$(( inicio_mib + margen_mib + SWAP_SIZE_MIB + ROOT_SIZE * 1024 + minimo_home_mib ))
    else
        necesario_mib=$(( inicio_mib + margen_mib + SWAP_SIZE_MIB + minimo_root_mib ))
    fi

    info "  • Disco: ${disco_mib}MiB | Necesario como mínimo: ${necesario_mib}MiB"

    if [ "$necesario_mib" -gt "$disco_mib" ]; then
        fatal "El disco $SELECTED_DISK (${disco_mib}MiB) es pequeño para esta configuración: arranque ${inicio_mib}MiB + swap ${SWAP_SIZE_MIB}MiB + raíz/home necesitan al menos ${necesario_mib}MiB. Reduce la swap o el tamaño de la raíz."
    fi
}

# Monta la raíz y /home según FILESYSTEM_TYPE y HOME_PARTITION.
# La raíz ya está formateada; la partición de home (si la hay) se formatea aquí.
# $1 = dispositivo raíz   $2 = dispositivo home (vacío si no hay partición aparte)
_auto_montar_raiz_y_home() {
    local root_dev="$1"
    local home_dev="$2"

    case "$ROOT_FS" in
        "btrfs")
            local con_home=false
            [ "$HOME_PARTITION" = "subvolume" ] && con_home=true

            btrfs_crear_subvolumenes "$root_dev" "$con_home"
            btrfs_montar_raiz "$root_dev"
            btrfs_montar_subvolumen "$root_dev" "@var_log" "/var/log"

            case "$HOME_PARTITION" in
                "subvolume")
                    btrfs_montar_subvolumen "$root_dev" "@home" "/home"
                    ;;
                "partition")
                    if [ -n "$home_dev" ]; then
                        formatear btrfs "$home_dev"
                        mkdir -p /mnt/home
                        esencial mount -o "$BTRFS_OPCIONES" "$home_dev" /mnt/home
                    fi
                    ;;
                *)
                    # /home vive dentro de @: solo se crea el directorio
                    mkdir -p /mnt/home
                    ;;
            esac
            ;;
        "xfs")
            esencial mount -t xfs "$root_dev" /mnt
            if [ "$HOME_PARTITION" = "partition" ] && [ -n "$home_dev" ]; then
                formatear xfs "$home_dev"
                mkdir -p /mnt/home
                esencial mount -t xfs -o noatime "$home_dev" /mnt/home
            fi
            ;;
        *)
            esencial mount "$root_dev" /mnt
            if [ "$HOME_PARTITION" = "partition" ] && [ -n "$home_dev" ]; then
                formatear ext4 "$home_dev"
                mkdir -p /mnt/home
                esencial mount "$home_dev" /mnt/home
            fi
            ;;
    esac
}

# Configura LUKS+LVM sobre una partición.
# Crea vg0 con los volúmenes swap (si SWAP_SIZE_MIB > 0), root y home (si
# HOME_PARTITION=partition); los formatea y los monta.
# $1 = partición a cifrar (ej: /dev/sda2)
_auto_cifrado_lvm() {
    local luks_dev="$1"

    luks_crear "$luks_dev" "cryptlvm" "$ENCRYPTION_KEY"

    # UUID de la cabecera LUKS (lo necesitan el gestor de arranque y crypttab)
    CRYPT_ROOT_UUID=$(uuid_de "$luks_dev")
    if [ -z "$CRYPT_ROOT_UUID" ]; then
        fatal "No se pudo obtener el UUID de $luks_dev"
    fi
    ok "UUID de la partición LUKS: $CRYPT_ROOT_UUID"

    # Crear LVM sobre el dispositivo descifrado
    info "Configurando LVM sobre cryptlvm..."
    esencial pvcreate --yes /dev/mapper/cryptlvm
    esencial vgcreate vg0 /dev/mapper/cryptlvm

    if [ "$SWAP_SIZE_MIB" -gt 0 ]; then
        esencial lvcreate --yes -L "${SWAP_SIZE_MIB}MiB" vg0 -n swap
        info "  • LV swap: ${SWAP_SIZE_MIB}MiB"
    fi

    if [ "$HOME_PARTITION" = "partition" ]; then
        esencial lvcreate --yes -L "$(( ROOT_SIZE * 1024 ))MiB" vg0 -n root
        esencial lvcreate --yes -l 100%FREE vg0 -n home
        info "  • LV root: $(( ROOT_SIZE * 1024 ))MiB | LV home: resto del disco"
    else
        esencial lvcreate --yes -l 100%FREE vg0 -n root
        info "  • LV root: 100% del espacio libre"
    fi

    esencial vgchange -a y vg0
    sleep 2
    udevadm settle --timeout=10
    ok "LVM configurado: vg0"
    lvs vg0

    if [ "$SWAP_SIZE_MIB" -gt 0 ]; then
        formatear swap /dev/vg0/swap
        esencial swapon /dev/vg0/swap
        ok "Swap cifrada activada: /dev/vg0/swap"
    fi

    local home_lv=""
    [ "$HOME_PARTITION" = "partition" ] && home_lv="/dev/vg0/home"

    formatear "$ROOT_FS" "/dev/vg0/root"
    _auto_montar_raiz_y_home "/dev/vg0/root" "$home_lv"
}

# =============================================================================
# FUNCIÓN PRINCIPAL: partition_auto
# =============================================================================
partition_auto() {
    titulo "Particionado automático: $SELECTED_DISK ($FILESYSTEM_TYPE)"

    disco_reiniciar_resultado

    # Sistema de archivos de la raíz: ext4 si no es uno de los conocidos
    case "$FILESYSTEM_TYPE" in
        "btrfs"|"xfs") ROOT_FS="$FILESYSTEM_TYPE" ;;
        *)             ROOT_FS="ext4" ;;
    esac

    info "  • Filesystem: $ROOT_FS"
    info "  • Home: $HOME_PARTITION"
    info "  • Firmware: $FIRMWARE_TYPE"

    # Los tamaños llegan en GB desde el programa; aquí se trabaja siempre en MiB
    if [ "$SWAP_TYPE" = "custom" ] && ! [[ "$SWAP_CUSTOM_SIZE" =~ ^[0-9]+$ ]]; then
        fatal "Tamaño de swap no válido: '$SWAP_CUSTOM_SIZE' (se espera un número entero de GB)"
    fi
    if [ "$HOME_PARTITION" = "partition" ] && ! [[ "$ROOT_SIZE" =~ ^[0-9]+$ ]]; then
        fatal "Tamaño de la partición raíz no válido: '$ROOT_SIZE' (se espera un número entero de GB)"
    fi
    if [ "$ENCRYPTION" = "true" ] && [ -z "$ENCRYPTION_KEY" ]; then
        fatal "Se pidió cifrado pero no hay clave de cifrado"
    fi

    local root_size_mib=$(( ${ROOT_SIZE:-0} * 1024 ))
    [ "$HOME_PARTITION" = "partition" ] && info "  • Tamaño de la raíz: ${root_size_mib}MiB"

    calcular_swap

    # ── Tabla de particiones ───────────────────────────────────────────────────
    #   UEFI                  → GPT
    #   BIOS                  → MBR
    #   BIOS y disco > 2TiB   → GPT con una partición «BIOS boot» de 1MiB para GRUB
    local disco_mib
    disco_mib=$(disco_tamano_mib) || fatal "No se pudo leer el tamaño del disco $SELECTED_DISK"

    local tabla="msdos"
    local bios_grub=false
    if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
        tabla="gpt"
    elif [ "$disco_mib" -gt "$AUTO_LIMITE_MBR_MIB" ]; then
        tabla="gpt"
        bios_grub=true
        aviso "Disco de más de 2TiB en modo BIOS: se usa una tabla GPT con una partición «BIOS boot» para GRUB"
        if [ "$BOOTLOADER" != "grub" ]; then
            aviso "En BIOS con tabla GPT solo se admite GRUB: se usará GRUB en lugar de $BOOTLOADER"
            BOOTLOADER="grub"
        fi
    fi

    # ── ¿Hace falta una partición de arranque aparte? ──────────────────────────
    #   UEFI           → partición EFI (fat32), montada en /boot
    #   BIOS + cifrado → /boot sin cifrar (ext4; fat32 si el gestor es Limine)
    #   BIOS + Limine  → /boot en fat32 (Limine solo sabe leer FAT)
    local boot_fs=""
    if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
        boot_fs="fat32"
    elif [ "$BOOTLOADER" = "limine" ]; then
        boot_fs="fat32"
    elif [ "$ENCRYPTION" = "true" ]; then
        boot_fs="ext4"
    fi

    local siguiente_mib=1      # MiB donde empieza la siguiente partición
    local num=1                # número de la siguiente partición
    local boot_part="" swap_part="" root_part="" home_part="" luks_part=""

    # Dónde empezarán los datos, para comprobar que todo cabe ANTES de borrar nada
    local inicio_datos_mib=1
    [ "$bios_grub" = true ] && inicio_datos_mib=$(( inicio_datos_mib + 1 ))
    [ -n "$boot_fs" ] && inicio_datos_mib=$(( inicio_datos_mib + AUTO_BOOT_MIB ))
    _auto_validar_tamanos "$inicio_datos_mib"

    disco_borrar_todo

    if [ "$tabla" = "gpt" ]; then
        titulo "Creando particiones (tabla GPT, arranque $FIRMWARE_TYPE)"
    else
        titulo "Creando particiones (tabla MBR, arranque BIOS Legacy)"
    fi
    esencial parted "$SELECTED_DISK" --script --align optimal mklabel "$tabla"

    # ── Partición «BIOS boot» (solo BIOS con GPT) ──────────────────────────────
    if [ "$bios_grub" = true ]; then
        esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "${siguiente_mib}MiB" "$(( siguiente_mib + 1 ))MiB"
        esencial parted "$SELECTED_DISK" --script set "$num" bios_grub on
        siguiente_mib=$(( siguiente_mib + 1 ))
        num=$(( num + 1 ))
    fi

    # ── Partición de arranque ──────────────────────────────────────────────────
    if [ -n "$boot_fs" ]; then
        local boot_fin_mib=$(( siguiente_mib + AUTO_BOOT_MIB ))
        if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart ESP fat32 "${siguiente_mib}MiB" "${boot_fin_mib}MiB"
            esencial parted "$SELECTED_DISK" --script set "$num" esp on
        else
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "$boot_fs" "${siguiente_mib}MiB" "${boot_fin_mib}MiB"
            # En GPT la marca "boot" significa partición EFI: solo se pone en MBR
            if [ "$tabla" = "msdos" ]; then
                esencial parted "$SELECTED_DISK" --script set "$num" boot on
            fi
        fi
        boot_part=$(get_partition_name "$SELECTED_DISK" "$num")
        siguiente_mib=$boot_fin_mib
        num=$(( num + 1 ))
    fi

    # ── Resto del disco ────────────────────────────────────────────────────────
    if [ "$ENCRYPTION" = "true" ]; then
        # Una sola partición cifrada; swap, raíz y home viven dentro como volúmenes LVM
        esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "${siguiente_mib}MiB" 100%
        luks_part=$(get_partition_name "$SELECTED_DISK" "$num")
    else
        if [ "$SWAP_SIZE_MIB" -gt 0 ]; then
            local swap_fin_mib=$(( siguiente_mib + SWAP_SIZE_MIB ))
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary linux-swap "${siguiente_mib}MiB" "${swap_fin_mib}MiB"
            swap_part=$(get_partition_name "$SELECTED_DISK" "$num")
            siguiente_mib=$swap_fin_mib
            num=$(( num + 1 ))
        fi

        local root_num=$num
        if [ "$HOME_PARTITION" = "partition" ]; then
            local root_fin_mib=$(( siguiente_mib + root_size_mib ))
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "$ROOT_FS" "${siguiente_mib}MiB" "${root_fin_mib}MiB"
            root_part=$(get_partition_name "$SELECTED_DISK" "$num")
            siguiente_mib=$root_fin_mib
            num=$(( num + 1 ))
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "$ROOT_FS" "${siguiente_mib}MiB" 100%
            home_part=$(get_partition_name "$SELECTED_DISK" "$num")
        else
            esencial parted "$SELECTED_DISK" --script --align optimal mkpart primary "$ROOT_FS" "${siguiente_mib}MiB" 100%
            root_part=$(get_partition_name "$SELECTED_DISK" "$num")
        fi

        # En BIOS con tabla MBR y sin partición de arranque, la marca de arranque va en la raíz
        if [ "$tabla" = "msdos" ] && [ -z "$boot_fs" ]; then
            esencial parted "$SELECTED_DISK" --script set "$root_num" boot on
        fi
    fi

    disco_releer_tabla

    # ── Formatear y montar ─────────────────────────────────────────────────────
    if [ -n "$boot_fs" ]; then
        formatear "$boot_fs" "$boot_part"
        fs_apuntar "$boot_fs"
    fi

    if [ "$ENCRYPTION" = "true" ]; then
        _auto_cifrado_lvm "$luks_part"

        USA_CIFRADO=true
        USA_LVM=true
        CRYPT_ROOT_NOMBRE="cryptlvm"
        CRYPT_ROOT_SOBRE_LVM=false
        ROOT_DISPOSITIVO="/dev/vg0/root"
        [ "$SWAP_SIZE_MIB" -gt 0 ] && SWAP_RESUME="/dev/vg0/swap"
        CRYPTTAB_LINEAS+=("cryptlvm UUID=${CRYPT_ROOT_UUID} none luks,discard")
    else
        if [ -n "$swap_part" ]; then
            formatear swap "$swap_part"
        fi
        formatear "$ROOT_FS" "$root_part"
        if [ -n "$swap_part" ]; then
            partprobe "$SELECTED_DISK"
            activar_swap "$swap_part"
        fi
        _auto_montar_raiz_y_home "$root_part" "$home_part"
    fi

    mkdir -p /mnt/boot
    if [ -n "$boot_part" ]; then
        esencial mount "$boot_part" /mnt/boot
    fi

    # ── Resultado para el resto del instalador ─────────────────────────────────
    fs_apuntar "$ROOT_FS"
    [ "$SWAP_SIZE_MIB" -gt 0 ] && fs_apuntar "swap"
    [ "$ROOT_FS" = "btrfs" ] && ROOT_SUBVOLUMEN="@"
    [ "$FIRMWARE_TYPE" = "UEFI" ] && ESP_MONTAJE="/boot"

    # Sin esto, pacstrap instalaría en la memoria del LiveCD
    mountpoint -q /mnt || fatal "La partición raíz no quedó montada en /mnt"

    ok "Particionado automático completado"
    lsblk -o NAME,FSTYPE,SIZE,MOUNTPOINT "$SELECTED_DISK"
    pausa
}
