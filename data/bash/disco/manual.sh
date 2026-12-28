# ================================================================================================
# disco/manual.sh — Particionado y formateado MANUAL (lo que se diseñó en el editor de particiones)
# ================================================================================================
# Solo define funciones; no hace nada al cargarse. Lo carga pasos/02-disco.sh
# cuando PARTITION_MODE="manual". Necesita disco/comun.sh y disco/btrfs.sh.
#
# Variables que lee (las escribe el editor de particiones en variables.sh):
#
#   MANUAL_TABLE_TYPE          gpt | mbr
#   MANUAL_DISK_SIZE_MIB       tamaño del disco cuando se diseñó, en MiB
#   MANUAL_REPARTITION         full     se borra todo el disco y se crea la tabla nueva
#                              partial  se conservan algunas particiones; el resto se borra/crea
#                              no       la tabla no cambia: solo se formatea y se monta
#   MANUAL_DELETE_PARTITIONS   números de las particiones del disco que hay que borrar
#   MANUAL_PARTITIONS          una entrada por partición, en orden de disco:
#       numero|tipo|tamano_MiB|sistema|montaje|etiqueta|cifrado|grupo_LVM|formatear|inicio_MiB|origen
#         tipo      primary | extended | logical
#         sistema   ext4 | btrfs | xfs | swap | fat32 | ntfs | lvm | none (extendida)
#                   o el nombre real del sistema si se conserva uno que el editor no maneja
#         montaje   none | / | /home | /var | /opt | /srv | /tmp | /boot | /boot/efi
#         cifrado   yes | no
#         grupo_LVM nombre del grupo de volúmenes si la partición es un volumen físico suyo
#         formatear yes | no
#         origen    new, o el número que tiene hoy la partición en el disco (se conserva)
#   MANUAL_PARTITION_KEYS      clave de cifrado de cada partición (mismo orden)
#   MANUAL_VG_NAME             nombre del grupo de volúmenes (vacío si no hay)
#   MANUAL_LVS                 una entrada por volumen lógico:
#       nombre|tamano_MiB|sistema|montaje|etiqueta|cifrado
#   MANUAL_LV_KEYS             clave de cifrado de cada volumen lógico (mismo orden)
#
# Todo se mide en MiB.
#
# Orden de trabajo de partition_manual:
#   1. _manual_leer                  pasa las entradas a listas
#      _manual_adaptar_boot          /boot en FAT32 si el gestor de arranque lo exige
#   2. _manual_validar               comprueba que el diseño se puede aplicar (no toca el disco)
#   3. _manual_aplicar_tabla         borra, agranda y crea particiones
#   4. _manual_preparar_volumenes    cifrado LUKS y LVM → lista de volúmenes finales
#   5. _manual_formatear             formatea solo lo marcado para formatear
#   6. _manual_montar                monta todo en /mnt
#   7. _manual_resultado             rellena el resultado para el resto del instalador

# Tamaño mínimo (MiB) de la partición EFI para poder guardar en ella los kernels
MANUAL_ESP_MINIMO_BOOT_MIB=300

# Una tabla MBR no puede direccionar más allá de 2TiB (en MiB)
MANUAL_LIMITE_MBR_MIB=$(( 2 * 1024 * 1024 ))

# ------------------------------------------------------------------------------------------------
# 1. Leer
# ------------------------------------------------------------------------------------------------
_manual_leer() {
    # Particiones (MP_*), una posición por entrada de MANUAL_PARTITIONS
    MP_NUM=(); MP_TIPO=(); MP_TAM=(); MP_FS=(); MP_MONTAJE=(); MP_ETIQUETA=()
    MP_CIFRADO=(); MP_VG=(); MP_FORMATEAR=(); MP_INICIO=(); MP_ORIGEN=(); MP_CLAVE=()
    MP_NUMREAL=()   # número que tiene de verdad en el disco tras aplicar la tabla
    MP_DEV=()       # dispositivo (/dev/sda3)
    MP_CRECER=()    # true si se conserva y se agrandó

    local entrada i=0
    local num tipo tam fs montaje etiqueta cifrado vg formatear inicio origen
    for entrada in "${MANUAL_PARTITIONS[@]}"; do
        IFS='|' read -r num tipo tam fs montaje etiqueta cifrado vg formatear inicio origen <<< "$entrada"
        MP_NUM[i]="$num";           MP_TIPO[i]="$tipo";       MP_TAM[i]="$tam"
        MP_FS[i]="$fs";             MP_MONTAJE[i]="$montaje"; MP_ETIQUETA[i]="$etiqueta"
        MP_CIFRADO[i]="$cifrado";   MP_VG[i]="$vg";           MP_FORMATEAR[i]="$formatear"
        MP_INICIO[i]="$inicio";     MP_ORIGEN[i]="$origen"
        MP_CLAVE[i]="${MANUAL_PARTITION_KEYS[i]:-}"
        MP_NUMREAL[i]="";           MP_DEV[i]="";             MP_CRECER[i]=false
        i=$(( i + 1 ))
    done

    # Volúmenes lógicos (ML_*), una posición por entrada de MANUAL_LVS
    ML_NOMBRE=(); ML_TAM=(); ML_FS=(); ML_MONTAJE=(); ML_ETIQUETA=(); ML_CIFRADO=(); ML_CLAVE=()
    i=0
    local nombre
    for entrada in "${MANUAL_LVS[@]}"; do
        IFS='|' read -r nombre tam fs montaje etiqueta cifrado <<< "$entrada"
        ML_NOMBRE[i]="$nombre";     ML_TAM[i]="$tam";         ML_FS[i]="$fs"
        ML_MONTAJE[i]="$montaje";   ML_ETIQUETA[i]="$etiqueta"; ML_CIFRADO[i]="$cifrado"
        ML_CLAVE[i]="${MANUAL_LV_KEYS[i]:-}"
        i=$(( i + 1 ))
    done
}

# ------------------------------------------------------------------------------------------------
# 1b. Adaptar /boot al gestor de arranque (no toca el disco)
# ------------------------------------------------------------------------------------------------
# Limine solo lee los kernels de una partición FAT. En BIOS eso obliga a que
# /boot sea FAT32 (en UEFI ya se usa la partición EFI). El gestor se elige
# después de diseñar las particiones, así que el editor no puede saberlo: si
# la partición /boot del diseño se va a formatear, aquí se pasa a FAT32, igual
# que hace el particionado automático. Si se conserva sin formatear no se
# toca, y el paso 5 instalará GRUB y lo avisará.
_manual_adaptar_boot() {
    [ "${BOOTLOADER:-grub}" = "limine" ] || return 0
    [ "$FIRMWARE_TYPE" != "UEFI" ] || return 0

    local i
    for i in "${!MP_NUM[@]}"; do
        [ "${MP_MONTAJE[i]}" = "/boot" ] || continue
        [ "${MP_FS[i]}" = "fat32" ] && continue

        if [ "${MP_FORMATEAR[i]}" = "yes" ]; then
            aviso "Limine solo lee particiones FAT: /boot se formateará en FAT32 en vez de ${MP_FS[i]}"
            MP_FS[i]="fat32"
        else
            aviso "Limine solo lee particiones FAT y /boot (${MP_FS[i]}) se conserva sin formatear: se instalará GRUB"
        fi
    done
}

# ------------------------------------------------------------------------------------------------
# 2. Validar (no toca el disco)
# ------------------------------------------------------------------------------------------------
_manual_validar() {
    info "Comprobando el diseño de particiones..."

    if [ ${#MP_NUM[@]} -eq 0 ]; then
        fatal "Particionado manual sin particiones: abre el editor de particiones y define al menos la raíz (/)"
    fi

    case "$MANUAL_TABLE_TYPE" in
        gpt|mbr) ;;
        *) fatal "Tipo de tabla de particiones no válido: '$MANUAL_TABLE_TYPE'" ;;
    esac
    case "$MANUAL_REPARTITION" in
        full|partial|no) ;;
        *) fatal "MANUAL_REPARTITION no válido: '$MANUAL_REPARTITION'" ;;
    esac

    if [ "$FIRMWARE_TYPE" != "UEFI" ] && [ "$MANUAL_TABLE_TYPE" = "gpt" ]; then
        fatal "Este equipo arrancó en modo BIOS/Legacy y el diseño usa una tabla GPT (la de UEFI). Reinicia el instalador en modo UEFI, si tu equipo lo admite, o crea una tabla MBR en el editor de particiones."
    fi
    if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$MANUAL_TABLE_TYPE" = "mbr" ]; then
        fatal "Este equipo arrancó en modo UEFI y el diseño usa una tabla MBR (la de BIOS/Legacy). Crea una tabla GPT en el editor de particiones, o reinicia el instalador en modo BIOS/Legacy."
    fi

    # El disco debe medir lo mismo que cuando se diseñó
    MANUAL_DISCO_MIB=$(disco_tamano_mib) || fatal "No se pudo leer el tamaño del disco $SELECTED_DISK"
    if [[ "${MANUAL_DISK_SIZE_MIB:-}" =~ ^[0-9]+$ ]]; then
        local diferencia=$(( MANUAL_DISCO_MIB - MANUAL_DISK_SIZE_MIB ))
        [ "$diferencia" -lt 0 ] && diferencia=$(( -diferencia ))
        if [ "$diferencia" -gt 8 ]; then
            fatal "El disco $SELECTED_DISK mide ${MANUAL_DISCO_MIB}MiB pero el diseño se hizo para ${MANUAL_DISK_SIZE_MIB}MiB. Vuelve a abrir el editor de particiones."
        fi
    fi

    local i raiz=0 efi=0
    for i in "${!MP_NUM[@]}"; do
        if ! [[ "${MP_NUM[i]}" =~ ^[0-9]+$ && "${MP_TAM[i]}" =~ ^[0-9]+$ && "${MP_INICIO[i]}" =~ ^[0-9]+$ ]]; then
            fatal "Entrada de partición no válida: ${MANUAL_PARTITIONS[i]}"
        fi
        case "${MP_TIPO[i]}" in
            primary|extended|logical) ;;
            *) fatal "Tipo de partición no válido: '${MP_TIPO[i]}'" ;;
        esac
        if [ "${MP_TIPO[i]}" != "primary" ] && [ "$MANUAL_TABLE_TYPE" = "gpt" ]; then
            fatal "Una tabla GPT no admite particiones extendidas ni lógicas"
        fi
        if [ "$MANUAL_TABLE_TYPE" = "mbr" ] && [ $(( MP_INICIO[i] + MP_TAM[i] )) -gt "$MANUAL_LIMITE_MBR_MIB" ]; then
            fatal "Una tabla MBR solo alcanza los primeros 2TiB del disco y la partición ${MP_NUM[i]} pasa de ahí. Vuelve a abrir el editor de particiones y redúcela."
        fi
        if [ "${MP_CIFRADO[i]}" = "yes" ] && [ -z "${MP_CLAVE[i]}" ]; then
            fatal "La partición ${MP_NUM[i]} está marcada para cifrar pero no tiene clave"
        fi
        [ "${MP_MONTAJE[i]}" = "/" ] && raiz=$(( raiz + 1 ))
        if [ "${MP_MONTAJE[i]}" = "/boot/efi" ]; then
            efi=$(( efi + 1 ))
            if [ "${MP_CIFRADO[i]}" = "yes" ]; then
                fatal "La partición EFI (/boot/efi) no se puede cifrar"
            fi
        fi
        if [ "${MP_MONTAJE[i]}" = "/boot" ] && [ "${MP_CIFRADO[i]}" = "yes" ]; then
            fatal "La partición /boot no se puede cifrar: el gestor de arranque no podría leerla"
        fi
    done

    for i in "${!ML_NOMBRE[@]}"; do
        if [ -z "${ML_NOMBRE[i]}" ] || ! [[ "${ML_TAM[i]}" =~ ^[0-9]+$ ]]; then
            fatal "Entrada de volumen lógico no válida: ${MANUAL_LVS[i]}"
        fi
        if [ "${ML_CIFRADO[i]}" = "yes" ] && [ -z "${ML_CLAVE[i]}" ]; then
            fatal "El volumen lógico ${ML_NOMBRE[i]} está marcado para cifrar pero no tiene clave"
        fi
        [ "${ML_MONTAJE[i]}" = "/" ] && raiz=$(( raiz + 1 ))
    done

    if [ "$raiz" -eq 0 ]; then
        fatal "Falta una partición con el punto de montaje «/» (raíz del sistema)"
    fi
    if [ "$raiz" -gt 1 ]; then
        fatal "Hay más de una partición con el punto de montaje «/»"
    fi
    if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$efi" -eq 0 ]; then
        fatal "Este equipo arranca en modo UEFI: falta una partición FAT32 montada en /boot/efi"
    fi
    if [ ${#ML_NOMBRE[@]} -gt 0 ] && [ -z "${MANUAL_VG_NAME:-}" ]; then
        fatal "Hay volúmenes lógicos definidos pero falta el nombre del grupo de volúmenes"
    fi

    # ── Cifrado de la raíz: comprobarlo ANTES de borrar nada ───────────────────
    local raiz_cifrada=false raiz_en_lv=false raiz_lv_cifrado=false
    local pvs=0 pvs_cifrados=0 tiene_boot=false esp_mib=0
    for i in "${!MP_NUM[@]}"; do
        [ "${MP_MONTAJE[i]}" = "/" ] && [ "${MP_CIFRADO[i]}" = "yes" ] && raiz_cifrada=true
        [ "${MP_MONTAJE[i]}" = "/boot" ] && tiene_boot=true
        [ "${MP_MONTAJE[i]}" = "/boot/efi" ] && esp_mib="${MP_TAM[i]}"
        if [ "${MP_FS[i]}" = "lvm" ] && [ -n "${MP_VG[i]}" ]; then
            pvs=$(( pvs + 1 ))
            [ "${MP_CIFRADO[i]}" = "yes" ] && pvs_cifrados=$(( pvs_cifrados + 1 ))
        fi
    done
    for i in "${!ML_NOMBRE[@]}"; do
        if [ "${ML_MONTAJE[i]}" = "/" ]; then
            raiz_en_lv=true
            [ "${ML_CIFRADO[i]}" = "yes" ] && raiz_lv_cifrado=true
        fi
    done

    if [ "$raiz_en_lv" = true ]; then
        if [ "$raiz_lv_cifrado" = true ] && [ "$pvs_cifrados" -gt 0 ]; then
            fatal "Combinación no admitida: la raíz está cifrada dentro de un volumen lógico cuyo grupo también está en una partición cifrada. Cifra solo una de las dos capas."
        fi
        if [ "$pvs_cifrados" -gt 0 ] && [ "$pvs" -ne 1 ]; then
            fatal "Combinación no admitida: el grupo de volúmenes de la raíz usa varias particiones y alguna está cifrada. Al arrancar solo se puede descifrar una."
        fi
        { [ "$raiz_lv_cifrado" = true ] || [ "$pvs_cifrados" -gt 0 ]; } && raiz_cifrada=true
    fi

    # Con la raíz cifrada los kernels tienen que estar fuera de ella: en una
    # partición /boot o, en UEFI, en la propia partición EFI si es bastante grande.
    if [ "$raiz_cifrada" = true ] && [ "$tiene_boot" = false ]; then
        if [ "$FIRMWARE_TYPE" != "UEFI" ] || [ "$esp_mib" -lt "$MANUAL_ESP_MINIMO_BOOT_MIB" ]; then
            fatal "La raíz está cifrada y no hay dónde guardar los kernels sin cifrar. Añade una partición /boot de unos 1024MiB (ext4) o, en UEFI, haz la partición EFI de al menos ${MANUAL_ESP_MINIMO_BOOT_MIB}MiB."
        fi
    fi

    ok "Diseño de particiones correcto"
}

# ------------------------------------------------------------------------------------------------
# 3. Tabla de particiones
# ------------------------------------------------------------------------------------------------

# Imprime "número inicio fin" (MiB, con decimales) de una partición que parted ve en el disco:
#   _manual_ver_particion numero <n>             la partición número n
#   _manual_ver_particion inicio <MiB> <tipo>    la que empieza más cerca de <MiB> (±2MiB)
#   _manual_ver_particion exacto <MiB> <tipo>    la que empieza justo en <MiB>
#                                                tipo = primary | extended | logical
# No imprime nada si no la encuentra.
_manual_ver_particion() {
    parted -ms "$SELECTED_DISK" unit MiB print 2>/dev/null | awk -F: \
        -v modo="$1" -v objetivo="$2" -v tipo="${3:-}" -v tabla="$MANUAL_TABLE_TYPE" '
        $1 ~ /^[0-9]+$/ {
            n = $1 + 0
            ini = $2; sub(/MiB/, "", ini)
            fin = $3; sub(/MiB/, "", fin)
            if (modo == "numero") {
                if (n == objetivo + 0) { print n, ini, fin; exit }
                next
            }
            # En MBR las lógicas son siempre la 5 en adelante
            if (tabla == "mbr") {
                if (tipo == "logical" && n < 5) next
                if (tipo != "logical" && n >= 5) next
            }
            d = ini - objetivo; if (d < 0) d = -d
            margen = (modo == "exacto") ? 0.02 : 2
            if (d <= margen && (mejor == "" || d < dmin)) { mejor = n " " ini " " fin; dmin = d }
        }
        END { if (modo != "numero" && mejor != "") print mejor }'
}

# Números de todas las particiones que parted ve en el disco, separados por espacios.
_manual_numeros() {
    parted -ms "$SELECTED_DISK" unit MiB print 2>/dev/null | awk -F: '$1 ~ /^[0-9]+$/ { printf "%d ", $1 }'
}

# Redondea hacia arriba un número con decimales:  _manual_techo 512.5 → 513
_manual_techo() {
    awk -v x="$1" 'BEGIN { y = int(x); if (y < x) y++; print y }'
}

# Redondea hacia abajo un número con decimales:  _manual_piso 512.9 → 512
_manual_piso() {
    awk -v x="$1" 'BEGIN { print int(x) }'
}

# Nombre que parted entiende para un sistema de archivos (vacío si no aplica)
_manual_fs_parted() {
    case "$1" in
        ext4|btrfs|xfs|fat32|ntfs) echo "$1" ;;
        swap) echo "linux-swap" ;;
        *) echo "" ;;
    esac
}

# Último sector de la partición número $1 (para acabar una lógica justo donde
# acaba su extendida, sin depender del redondeo a MiB).
_manual_ultimo_sector() {
    parted -ms "$SELECTED_DISK" unit s print 2>/dev/null | awk -F: -v n="$1" '
        $1 ~ /^[0-9]+$/ && $1 + 0 == n + 0 { fin = $3; sub(/s$/, "", fin); print fin; exit }'
}

# Cómo decirle a parted dónde acaba una partición.
#   $1 = final en MiB   $2 = true si es lógica
# Usa MANUAL_LIMITE_MIB (último MiB utilizable del disco) y, para las lógicas,
# MANUAL_EXT_FIN_MIB / MANUAL_EXT_FIN_SECTOR (dónde acaba la extendida).
#   • Hasta el final del disco se escribe "100%": pedir el MiB exacto falla en
#     MBR (el último sector es el anterior) y en GPT (ahí va la copia de la tabla).
#   • Una lógica que llega al final de la extendida acaba en su mismo sector.
_manual_fin_texto() {
    local fin="$1" logica="$2"
    if [ "$logica" = true ]; then
        if [ "${MANUAL_EXT_FIN_MIB:-0}" -gt 0 ] && [ "$fin" -ge "$MANUAL_EXT_FIN_MIB" ]; then
            echo "${MANUAL_EXT_FIN_SECTOR}s"
        else
            echo "${fin}MiB"
        fi
    elif [ "$fin" -ge "$MANUAL_LIMITE_MIB" ]; then
        echo "100%"
    else
        echo "${fin}MiB"
    fi
}

# ¿Es lógica la partición i?  (las lógicas viven dentro de la extendida)
_manual_es_logica() {
    [ "${MP_TIPO[$1]}" = "logical" ]
}

_manual_aplicar_tabla() {
    titulo "Aplicando la tabla de particiones ($MANUAL_REPARTITION)"

    local tabla_parted="gpt"
    [ "$MANUAL_TABLE_TYPE" = "mbr" ] && tabla_parted="msdos"

    # Último MiB utilizable: GPT guarda una copia de la tabla al final del disco
    local limite_mib="$MANUAL_DISCO_MIB"
    [ "$MANUAL_TABLE_TYPE" = "gpt" ] && limite_mib=$(( MANUAL_DISCO_MIB - 1 ))
    MANUAL_LIMITE_MIB="$limite_mib"
    MANUAL_EXT_FIN_MIB=0          # dónde acaba la extendida (MiB hacia abajo); 0 = no hay
    MANUAL_EXT_FIN_SECTOR=0       # su último sector

    # Dónde empieza y acaba DE VERDAD cada partición en el disco (MiB con decimales).
    # Es lo único fiable para identificarlas: en MBR las lógicas cambian de número
    # cada vez que se crea o se borra otra lógica.
    MP_INI_REAL=(); MP_FIN_REAL=()

    local i j n

    case "$MANUAL_REPARTITION" in
        "full")
            info "Se borra todo el disco y se crea una tabla $MANUAL_TABLE_TYPE nueva"
            disco_borrar_todo
            esencial parted "$SELECTED_DISK" --script mklabel "$tabla_parted"
            ;;
        "partial")
            # De la más alta a la más baja: así se borran las lógicas antes que su
            # extendida, y borrar una lógica no cambia el número de las que faltan
            for n in $(printf '%s\n' "${MANUAL_DELETE_PARTITIONS[@]}" | sort -rn); do
                [[ "$n" =~ ^[0-9]+$ ]] || continue
                info "Borrando la partición $n"
                wipefs -af "$(get_partition_name "$SELECTED_DISK" "$n")" 2>/dev/null || true
                esencial parted "$SELECTED_DISK" --script rm "$n"
            done
            disco_releer_tabla
            ;;
        "no")
            info "La tabla de particiones no cambia"
            ;;
    esac

    # ── Particiones que se conservan ───────────────────────────────────────────
    # Se localizan por su número recién hechos los borrados, que es cuando ese
    # número se puede calcular: las primarias lo mantienen y cada lógica baja
    # uno por cada lógica borrada que tuviera delante.
    local datos ini_real fin_real fin_pedido borradas b es_logica
    for i in "${!MP_NUM[@]}"; do
        [ "${MP_ORIGEN[i]}" = "new" ] && continue

        es_logica=false
        _manual_es_logica "$i" && es_logica=true
        n="${MP_ORIGEN[i]}"
        if _manual_es_logica "$i" && [ "$MANUAL_REPARTITION" = "partial" ]; then
            borradas=0
            for b in "${MANUAL_DELETE_PARTITIONS[@]}"; do
                if [[ "$b" =~ ^[0-9]+$ ]] && [ "$b" -ge 5 ] && [ "$b" -lt "$n" ]; then
                    borradas=$(( borradas + 1 ))
                fi
            done
            n=$(( n - borradas ))
        fi

        datos=$(_manual_ver_particion numero "$n")
        if [ -z "$datos" ]; then
            fatal "La partición ${MP_ORIGEN[i]}, que debía conservarse, ya no está en el disco. Vuelve a abrir el editor de particiones."
        fi
        read -r _ ini_real fin_real <<< "$datos"

        # ¿Se agrandó? (una partición conservada nunca se mueve ni se encoge)
        fin_pedido=$(( $(_manual_techo "$ini_real") + MP_TAM[i] ))
        [ "$fin_pedido" -gt "$limite_mib" ] && fin_pedido="$limite_mib"
        if [ "$es_logica" = true ] && [ "$MANUAL_EXT_FIN_MIB" -gt 0 ] && [ "$fin_pedido" -gt "$MANUAL_EXT_FIN_MIB" ]; then
            fin_pedido="$MANUAL_EXT_FIN_MIB"
        fi
        if [ "$fin_pedido" -gt $(( $(_manual_techo "$fin_real") + 1 )) ]; then
            info "Agrandando la partición $n hasta ${fin_pedido}MiB"
            esencial parted "$SELECTED_DISK" --script resizepart "$n" "$(_manual_fin_texto "$fin_pedido" "$es_logica")"
            MP_CRECER[i]=true
            datos=$(_manual_ver_particion numero "$n")
            read -r _ ini_real fin_real <<< "$datos"
        fi

        MP_INI_REAL[i]="$ini_real"
        MP_FIN_REAL[i]="$fin_real"

        # La extendida va antes que sus lógicas en la lista: queda apuntado dónde
        # acaba para cuando les toque a ellas
        if [ "${MP_TIPO[i]}" = "extended" ]; then
            MANUAL_EXT_FIN_MIB=$(_manual_piso "$fin_real")
            MANUAL_EXT_FIN_SECTOR=$(_manual_ultimo_sector "$n")
        fi
    done

    # ── Particiones nuevas, en orden de disco ──────────────────────────────────
    local inicio fin fin_txt fs_parted nombre numeros_antes nuevos tope
    local fin_anterior=0            # dónde acaba la última primaria/extendida colocada
    local fin_logica_anterior=0     # dónde acaba la última lógica colocada
    for i in "${!MP_NUM[@]}"; do
        if [ "${MP_ORIGEN[i]}" != "new" ]; then
            # Recordar dónde acaba, para que la siguiente nueva no la pise
            if _manual_es_logica "$i"; then
                fin_logica_anterior=$(_manual_techo "${MP_FIN_REAL[i]}")
            else
                fin_anterior=$(_manual_techo "${MP_FIN_REAL[i]}")
                if [ "${MP_TIPO[i]}" = "extended" ]; then
                    # Sus lógicas empiezan dentro de ella
                    fin_logica_anterior=$(_manual_techo "${MP_INI_REAL[i]}")
                fi
            fi
            continue
        fi

        inicio="${MP_INICIO[i]}"
        fin=$(( MP_INICIO[i] + MP_TAM[i] ))

        # Hasta dónde puede llegar sin pisar a la siguiente partición conservada
        # de su misma clase (primarias con primarias, lógicas con lógicas)
        tope=""
        for j in "${!MP_NUM[@]}"; do
            [ "$j" -gt "$i" ] || continue
            [ "${MP_ORIGEN[j]}" = "new" ] && continue
            if _manual_es_logica "$i"; then
                _manual_es_logica "$j" || continue
                # 1MiB libre delante de la siguiente lógica: ahí va su cabecera (EBR)
                tope=$(( $(_manual_piso "${MP_INI_REAL[j]}") - 1 ))
            else
                _manual_es_logica "$j" && continue
                tope=$(_manual_piso "${MP_INI_REAL[j]}")
            fi
            break
        done

        if _manual_es_logica "$i"; then
            # Cada lógica necesita 1MiB delante para su cabecera (EBR)
            inicio=$(( inicio + 1 ))
            [ "$inicio" -le "$fin_logica_anterior" ] && inicio=$(( fin_logica_anterior + 1 ))
            # Una lógica nunca sale de la extendida
            if [ "$MANUAL_EXT_FIN_MIB" -gt 0 ] && [ "$fin" -gt "$MANUAL_EXT_FIN_MIB" ]; then
                fin="$MANUAL_EXT_FIN_MIB"
            fi
        else
            # El primer MiB del disco es de la tabla de particiones
            [ "$inicio" -lt 1 ] && inicio=1
            [ "$inicio" -lt "$fin_anterior" ] && inicio="$fin_anterior"
        fi

        if [ -n "$tope" ] && [ "$fin" -gt "$tope" ]; then
            info "La partición ${MP_NUM[i]} se recorta $(( fin - tope ))MiB para no pisar la siguiente, que se conserva"
            fin="$tope"
        fi

        es_logica=false
        _manual_es_logica "$i" && es_logica=true
        fin_txt=$(_manual_fin_texto "$fin" "$es_logica")
        if [ "$fin" -le "$inicio" ]; then
            fatal "La partición ${MP_NUM[i]} no cabe donde se diseñó (inicio ${inicio}MiB, fin ${fin}MiB)"
        fi

        fs_parted=$(_manual_fs_parted "${MP_FS[i]}")
        numeros_antes=" $(_manual_numeros)"

        case "${MP_TIPO[i]}" in
            "extended")
                info "Creando partición extendida: ${inicio}MiB → $fin_txt"
                esencial parted "$SELECTED_DISK" --script --align optimal mkpart extended "${inicio}MiB" "$fin_txt"
                ;;
            "logical")
                info "Creando partición lógica (${MP_FS[i]}): ${inicio}MiB → $fin_txt"
                # shellcheck disable=SC2086  # fs_parted puede ir vacío
                esencial parted "$SELECTED_DISK" --script --align optimal mkpart logical $fs_parted "${inicio}MiB" "$fin_txt"
                ;;
            *)
                # En GPT el primer argumento es el nombre de la partición
                nombre="primary"
                [ "$MANUAL_TABLE_TYPE" = "gpt" ] && [ "${MP_MONTAJE[i]}" = "/boot/efi" ] && nombre="ESP"
                info "Creando partición (${MP_FS[i]}): ${inicio}MiB → $fin_txt"
                # shellcheck disable=SC2086
                esencial parted "$SELECTED_DISK" --script --align optimal mkpart "$nombre" $fs_parted "${inicio}MiB" "$fin_txt"
                ;;
        esac

        # Localizar la partición recién creada.
        #   Lógicas: por donde empieza (su número no sirve: al crear una lógica
        #            parted renumera todas las lógicas en orden de disco).
        #   Resto:   es el número que no estaba antes; si no queda claro, por donde empieza.
        datos=""
        if ! _manual_es_logica "$i"; then
            nuevos=""
            for n in $(_manual_numeros); do
                case "$numeros_antes" in
                    *" $n "*) ;;
                    *) nuevos="$nuevos $n" ;;
                esac
            done
            # shellcheck disable=SC2086
            set -- $nuevos
            [ $# -eq 1 ] && datos=$(_manual_ver_particion numero "$1")
        fi
        [ -z "$datos" ] && datos=$(_manual_ver_particion inicio "$inicio" "${MP_TIPO[i]}")
        if [ -z "$datos" ]; then
            fatal "No se encuentra la partición recién creada que empieza en ${inicio}MiB"
        fi
        read -r n ini_real fin_real <<< "$datos"
        MP_INI_REAL[i]="$ini_real"
        MP_FIN_REAL[i]="$fin_real"

        if _manual_es_logica "$i"; then
            fin_logica_anterior=$(_manual_techo "$fin_real")
        else
            fin_anterior=$(_manual_techo "$fin_real")
            if [ "${MP_TIPO[i]}" = "extended" ]; then
                fin_logica_anterior=$(_manual_techo "$ini_real")
                MANUAL_EXT_FIN_MIB=$(_manual_piso "$fin_real")
                MANUAL_EXT_FIN_SECTOR=$(_manual_ultimo_sector "$n")
            fi
        fi

        # Marcas de la partición (con el número que tiene en este momento)
        if [ "${MP_MONTAJE[i]}" = "/boot/efi" ]; then
            esencial parted "$SELECTED_DISK" --script set "$n" esp on
        fi
        if [ "${MP_FS[i]}" = "lvm" ]; then
            esencial parted "$SELECTED_DISK" --script set "$n" lvm on
        fi
    done

    disco_releer_tabla

    # ── Número y dispositivo definitivos de cada partición ─────────────────────
    # Con la tabla ya terminada, cada partición se busca por donde empieza.
    for i in "${!MP_NUM[@]}"; do
        datos=$(_manual_ver_particion exacto "${MP_INI_REAL[i]}" "${MP_TIPO[i]}")
        if [ -z "$datos" ]; then
            fatal "No se encuentra en el disco la partición que empieza en ${MP_INI_REAL[i]}MiB"
        fi
        read -r n _ _ <<< "$datos"
        MP_NUMREAL[i]="$n"
        MP_DEV[i]=$(get_partition_name "$SELECTED_DISK" "$n")
        if ! es_dispositivo_bloque "${MP_DEV[i]}"; then
            fatal "No aparece el dispositivo ${MP_DEV[i]} después de particionar"
        fi
        if [ "$n" != "${MP_NUM[i]}" ]; then
            info "La partición prevista como ${MP_NUM[i]} es la número $n en el disco"
        fi
    done

    # En BIOS la marca de arranque va en /boot si existe; si no, en la raíz.
    # Solo en particiones primarias (la raíz puede estar en LVM o ser lógica).
    if [ "$FIRMWARE_TYPE" != "UEFI" ] && [ "$MANUAL_REPARTITION" != "no" ]; then
        local arranque=""
        for i in "${!MP_NUM[@]}"; do
            [ "${MP_TIPO[i]}" = "primary" ] || continue
            if [ "${MP_MONTAJE[i]}" = "/boot" ]; then
                arranque="${MP_NUMREAL[i]}"
                break
            fi
            [ "${MP_MONTAJE[i]}" = "/" ] && arranque="${MP_NUMREAL[i]}"
        done
        if [ -n "$arranque" ]; then
            parted "$SELECTED_DISK" --script set "$arranque" boot on || aviso "No se pudo poner la marca de arranque en la partición $arranque"
        fi
    fi

    ok "Tabla de particiones aplicada"
    parted "$SELECTED_DISK" --script unit MiB print || true
}

# ------------------------------------------------------------------------------------------------
# 4. Volúmenes: cifrado y LVM
# ------------------------------------------------------------------------------------------------
# De aquí sale la lista de "volúmenes finales" (MV_*): lo que de verdad se
# formatea y se monta. Puede ser una partición, un volumen lógico, o lo que
# queda al abrir un contenedor LUKS encima de cualquiera de los dos.

# Elige un nombre para /dev/mapper según para qué sirve el volumen, sin repetir.
#   $1 = montaje   $2 = sistema   $3 = texto de reserva (número o nombre)
_manual_nombre_luks() {
    local base
    case "$1" in
        "/")  base="cryptroot" ;;
        /*)   base="crypt$(printf '%s' "${1#/}" | tr -c 'a-zA-Z0-9' '_')" ;;
        *)
            case "$2" in
                lvm)  base="cryptlvm" ;;
                swap) base="cryptswap" ;;
                *)    base="crypt$(printf '%s' "$3" | tr -c 'a-zA-Z0-9' '_')" ;;
            esac
            ;;
    esac

    local nombre="$base" sufijo=2 usado
    while :; do
        usado=false
        local existente
        for existente in "${MANUAL_LUKS_NOMBRES[@]}"; do
            [ "$existente" = "$nombre" ] && usado=true
        done
        [ "$usado" = false ] && [ ! -e "/dev/mapper/$nombre" ] && break
        nombre="${base}${sufijo}"
        sufijo=$(( sufijo + 1 ))
    done
    echo "$nombre"
}

# Apunta un volumen final.
#   $1 dispositivo  $2 sistema  $3 montaje  $4 etiqueta  $5 formatear(yes|no)
#   $6 tamaño MiB   $7 crecer(true|false)   $8 dispositivo LUKS de debajo (o vacío)
#   $9 nombre LUKS (o vacío)   $10 está sobre un volumen lógico (true|false)
_manual_apuntar_volumen() {
    local k=${#MV_DEV[@]}
    MV_DEV[k]="$1";        MV_FS[k]="$2";          MV_MONTAJE[k]="$3"
    MV_ETIQUETA[k]="$4";   MV_FORMATEAR[k]="$5";   MV_TAM[k]="$6"
    MV_CRECER[k]="$7";     MV_LUKS_DEV[k]="$8";    MV_LUKS_NOMBRE[k]="$9"
    MV_EN_LV[k]="${10}"
}

_manual_preparar_volumenes() {
    MV_DEV=(); MV_FS=(); MV_MONTAJE=(); MV_ETIQUETA=(); MV_FORMATEAR=(); MV_TAM=()
    MV_CRECER=(); MV_LUKS_DEV=(); MV_LUKS_NOMBRE=(); MV_EN_LV=()

    MANUAL_LUKS_NOMBRES=()      # nombres de /dev/mapper ya usados
    MANUAL_LUKS_BASES=()        # dispositivo cifrado de cada uno (mismo orden)
    MANUAL_PVS=()               # volúmenes físicos del grupo
    MANUAL_PVS_LUKS_DEV=()      # particiones cifradas que hay debajo de algún volumen físico
    MANUAL_PVS_LUKS_NOMBRE=()

    local i dev nombre luks_dev luks_nombre

    # ── Particiones ────────────────────────────────────────────────────────────
    for i in "${!MP_NUM[@]}"; do
        [ "${MP_TIPO[i]}" = "extended" ] && continue

        dev="${MP_DEV[i]}"
        luks_dev=""
        luks_nombre=""

        if [ "${MP_CIFRADO[i]}" = "yes" ]; then
            nombre=$(_manual_nombre_luks "${MP_MONTAJE[i]}" "${MP_FS[i]}" "${MP_NUMREAL[i]}")
            luks_crear "$dev" "$nombre" "${MP_CLAVE[i]}"
            MANUAL_LUKS_NOMBRES+=("$nombre")
            MANUAL_LUKS_BASES+=("$dev")
            luks_dev="$dev"
            luks_nombre="$nombre"
            dev="/dev/mapper/$nombre"
            USA_CIFRADO=true
        fi

        case "${MP_FS[i]}" in
            "lvm")
                if [ -n "${MP_VG[i]}" ] && [ -n "${MANUAL_VG_NAME:-}" ]; then
                    MANUAL_PVS+=("$dev")
                    if [ -n "$luks_dev" ]; then
                        MANUAL_PVS_LUKS_DEV+=("$luks_dev")
                        MANUAL_PVS_LUKS_NOMBRE+=("$luks_nombre")
                    fi
                else
                    info "La partición LVM ${MP_DEV[i]} no pertenece al grupo de volúmenes: no se toca"
                fi
                ;;
            "none"|"unknown"|"")
                ;;
            *)
                if [ "${MP_MONTAJE[i]}" != "none" ] || [ "${MP_FS[i]}" = "swap" ] || [ "${MP_FORMATEAR[i]}" = "yes" ]; then
                    _manual_apuntar_volumen "$dev" "${MP_FS[i]}" "${MP_MONTAJE[i]}" "${MP_ETIQUETA[i]}" \
                        "${MP_FORMATEAR[i]}" "${MP_TAM[i]}" "${MP_CRECER[i]}" "$luks_dev" "$luks_nombre" false
                fi
                ;;
        esac
    done

    # ── LVM ────────────────────────────────────────────────────────────────────
    if [ ${#ML_NOMBRE[@]} -gt 0 ]; then
        if [ ${#MANUAL_PVS[@]} -eq 0 ]; then
            fatal "Hay volúmenes lógicos definidos pero ninguna partición LVM asignada al grupo «$MANUAL_VG_NAME»"
        fi

        titulo "Creando el grupo de volúmenes «$MANUAL_VG_NAME»"
        for dev in "${MANUAL_PVS[@]}"; do
            esencial pvcreate --yes -ff "$dev"
        done
        esencial vgcreate --yes "$MANUAL_VG_NAME" "${MANUAL_PVS[@]}"
        USA_LVM=true

        local libre_mib
        for i in "${!ML_NOMBRE[@]}"; do
            # Espacio libre del grupo, en MiB enteros
            libre_mib=$(vgs --noheadings --nosuffix --units m -o vg_free "$MANUAL_VG_NAME" 2>/dev/null | tr -d ' ' | cut -d. -f1)
            [[ "$libre_mib" =~ ^[0-9]+$ ]] || libre_mib=0

            if [ "${ML_TAM[i]}" -ge "$libre_mib" ]; then
                # LVM reserva algo para sus cabeceras: el último volumen se queda con lo que haya
                info "Volumen lógico ${ML_NOMBRE[i]}: todo el espacio libre (${libre_mib}MiB; se pidieron ${ML_TAM[i]}MiB)"
                esencial lvcreate --yes -l 100%FREE -n "${ML_NOMBRE[i]}" "$MANUAL_VG_NAME"
            else
                info "Volumen lógico ${ML_NOMBRE[i]}: ${ML_TAM[i]}MiB"
                esencial lvcreate --yes -L "${ML_TAM[i]}MiB" -n "${ML_NOMBRE[i]}" "$MANUAL_VG_NAME"
            fi
        done

        esencial vgchange -a y "$MANUAL_VG_NAME"
        sleep 2
        udevadm settle --timeout=10
        lvs "$MANUAL_VG_NAME"

        for i in "${!ML_NOMBRE[@]}"; do
            dev="/dev/$MANUAL_VG_NAME/${ML_NOMBRE[i]}"
            luks_dev=""
            luks_nombre=""

            if [ "${ML_CIFRADO[i]}" = "yes" ]; then
                nombre=$(_manual_nombre_luks "${ML_MONTAJE[i]}" "${ML_FS[i]}" "${ML_NOMBRE[i]}")
                luks_crear "$dev" "$nombre" "${ML_CLAVE[i]}"
                MANUAL_LUKS_NOMBRES+=("$nombre")
                MANUAL_LUKS_BASES+=("$dev")
                luks_dev="$dev"
                luks_nombre="$nombre"
                dev="/dev/mapper/$nombre"
                USA_CIFRADO=true
            fi

            # Un volumen lógico siempre es nuevo: se formatea
            _manual_apuntar_volumen "$dev" "${ML_FS[i]}" "${ML_MONTAJE[i]}" "${ML_ETIQUETA[i]}" \
                yes "${ML_TAM[i]}" false "$luks_dev" "$luks_nombre" true
        done
    fi
}

# ------------------------------------------------------------------------------------------------
# 5. Formatear
# ------------------------------------------------------------------------------------------------
_manual_formatear() {
    titulo "Formateando"

    local k
    for k in "${!MV_DEV[@]}"; do
        if [ "${MV_FORMATEAR[k]}" = "yes" ]; then
            formatear "${MV_FS[k]}" "${MV_DEV[k]}" "${MV_ETIQUETA[k]}"
        else
            info "Se conserva sin formatear: ${MV_DEV[k]} (${MV_FS[k]})"
            # Una partición ext4 conservada que se agrandó: estirar el sistema de archivos
            if [ "${MV_CRECER[k]}" = true ] && [ "${MV_FS[k]}" = "ext4" ]; then
                e2fsck -fy "${MV_DEV[k]}" || true
                resize2fs "${MV_DEV[k]}" || aviso "No se pudo agrandar el sistema de archivos de ${MV_DEV[k]}"
            fi
        fi

        if [ "${MV_FS[k]}" = "swap" ]; then
            activar_swap "${MV_DEV[k]}"
            SWAP_SIZE_MIB=$(( SWAP_SIZE_MIB + MV_TAM[k] ))
        fi
    done
}

# ------------------------------------------------------------------------------------------------
# 6. Montar
# ------------------------------------------------------------------------------------------------

# Monta un volumen final en /mnt<montaje> con las opciones de su sistema de archivos.
_manual_montar_volumen() {
    local k="$1"
    local destino="/mnt${MV_MONTAJE[k]}"

    mkdir -p "$destino"
    info "Montando ${MV_DEV[k]} (${MV_FS[k]}) en ${MV_MONTAJE[k]}"

    case "${MV_FS[k]}" in
        "btrfs") esencial mount -o "$BTRFS_OPCIONES" "${MV_DEV[k]}" "$destino" ;;
        "xfs")   esencial mount -t xfs -o noatime "${MV_DEV[k]}" "$destino" ;;
        "fat32") esencial mount -t vfat -o umask=0077 "${MV_DEV[k]}" "$destino" ;;
        "ntfs")  esencial mount -t ntfs3 "${MV_DEV[k]}" "$destino" ;;
        *)       esencial mount "${MV_DEV[k]}" "$destino" ;;
    esac

    # Sistemas conservados que se agrandaron y solo se pueden estirar montados
    if [ "${MV_CRECER[k]}" = true ] && [ "${MV_FORMATEAR[k]}" != "yes" ]; then
        case "${MV_FS[k]}" in
            "btrfs") btrfs filesystem resize max "$destino" || aviso "No se pudo agrandar el btrfs de ${MV_DEV[k]}" ;;
            "xfs")   xfs_growfs "$destino" || aviso "No se pudo agrandar el xfs de ${MV_DEV[k]}" ;;
        esac
    fi
}

_manual_montar() {
    titulo "Montando particiones"

    local k
    MANUAL_K_RAIZ=-1
    local k_esp=-1 tiene_boot=false tiene_home=false tiene_var=false
    for k in "${!MV_DEV[@]}"; do
        case "${MV_MONTAJE[k]}" in
            "/")         MANUAL_K_RAIZ=$k ;;
            "/boot")     tiene_boot=true ;;
            "/boot/efi") k_esp=$k ;;
            "/home")     tiene_home=true ;;
            "/var")      tiene_var=true ;;
        esac
    done

    if [ "$MANUAL_K_RAIZ" -lt 0 ]; then
        fatal "No se encontró el volumen de la raíz (/)"
    fi

    local raiz_dev="${MV_DEV[MANUAL_K_RAIZ]}"
    ROOT_FS="${MV_FS[MANUAL_K_RAIZ]}"

    case "$ROOT_FS" in
        ext4|btrfs|xfs) ;;
        *) fatal "La raíz (/) debe ser ext4, btrfs o xfs; se eligió '$ROOT_FS'" ;;
    esac

    if [ "${MV_FORMATEAR[MANUAL_K_RAIZ]}" != "yes" ]; then
        aviso "La raíz (/) se conserva SIN formatear: si contiene otro sistema, la instalación fallará al copiar archivos"
    fi

    # ── ¿La raíz está cifrada? Entonces los kernels no pueden vivir dentro ─────
    local raiz_cifrada=false
    [ -n "${MV_LUKS_DEV[MANUAL_K_RAIZ]}" ] && raiz_cifrada=true
    if [ "${MV_EN_LV[MANUAL_K_RAIZ]}" = true ] && [ ${#MANUAL_PVS_LUKS_DEV[@]} -gt 0 ]; then
        raiz_cifrada=true
    fi

    # systemd-boot y Limine solo leen kernels de una partición FAT
    local arranque_pide_fat=false
    case "$BOOTLOADER" in
        systemd-boot|limine) arranque_pide_fat=true ;;
    esac

    if [ "$tiene_boot" = false ] && { [ "$raiz_cifrada" = true ] || [ "$arranque_pide_fat" = true ]; }; then
        if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$k_esp" -ge 0 ] && [ "${MV_TAM[k_esp]}" -ge "$MANUAL_ESP_MINIMO_BOOT_MIB" ]; then
            aviso "La partición EFI se montará en /boot (en vez de /boot/efi) para guardar en ella los kernels"
            MV_MONTAJE[k_esp]="/boot"
        elif [ "$raiz_cifrada" = true ]; then
            fatal "La raíz está cifrada y no hay dónde guardar los kernels sin cifrar. Añade una partición /boot de unos 1024MiB (ext4) o haz la partición EFI de al menos ${MANUAL_ESP_MINIMO_BOOT_MIB}MiB."
        elif [ "$FIRMWARE_TYPE" = "UEFI" ]; then
            aviso "$BOOTLOADER necesita los kernels en una partición FAT y la EFI mide menos de ${MANUAL_ESP_MINIMO_BOOT_MIB}MiB: se usará GRUB"
        fi
    fi

    # ── Raíz ───────────────────────────────────────────────────────────────────
    local con_home=false
    if [ "$ROOT_FS" = "btrfs" ]; then
        if [ "${MV_FORMATEAR[MANUAL_K_RAIZ]}" = "yes" ]; then
            # Mismo esquema que el particionado automático: @, @var_log y @home
            # (este último solo si /home no va en otra partición)
            [ "$tiene_home" = false ] && con_home=true
            btrfs_crear_subvolumenes "$raiz_dev" "$con_home"
            btrfs_montar_raiz "$raiz_dev"
            ROOT_SUBVOLUMEN="@"
            if [ "$tiene_var" = false ]; then
                btrfs_montar_subvolumen "$raiz_dev" "@var_log" "/var/log"
            fi
            if [ "$con_home" = true ]; then
                btrfs_montar_subvolumen "$raiz_dev" "@home" "/home"
            fi
        else
            # Raíz btrfs conservada: usar su subvolumen @ si lo tiene
            esencial mount "$raiz_dev" /mnt
            if [ -d /mnt/@ ]; then
                esencial umount /mnt
                btrfs_montar_raiz "$raiz_dev"
                ROOT_SUBVOLUMEN="@"
            else
                esencial umount /mnt
                esencial mount -o "$BTRFS_OPCIONES" "$raiz_dev" /mnt
            fi
        fi
    elif [ "$ROOT_FS" = "xfs" ]; then
        esencial mount -t xfs "$raiz_dev" /mnt
    else
        esencial mount "$raiz_dev" /mnt
    fi

    # ── Resto, del punto de montaje más corto al más largo (/boot antes que /boot/efi)
    while read -r _ k; do
        [ -n "$k" ] || continue
        _manual_montar_volumen "$k"
    done < <(
        for k in "${!MV_DEV[@]}"; do
            case "${MV_MONTAJE[k]}" in
                "/"|"none"|"") ;;
                /*) echo "${#MV_MONTAJE[k]} $k" ;;
            esac
        done | sort -n
    )

    mkdir -p /mnt/boot
    mountpoint -q /mnt || fatal "La partición raíz no quedó montada en /mnt"
}

# ------------------------------------------------------------------------------------------------
# 7. Resultado para el resto del instalador
# ------------------------------------------------------------------------------------------------
_manual_resultado() {
    local k

    for k in "${!MV_DEV[@]}"; do
        if [ "${MV_FS[k]}" = "swap" ] || [[ "${MV_MONTAJE[k]}" == /* ]]; then
            fs_apuntar "${MV_FS[k]}"
        fi
        if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "${MV_FS[k]}" = "fat32" ]; then
            case "${MV_MONTAJE[k]}" in
                "/boot/efi") ESP_MONTAJE="/boot/efi" ;;
                "/boot")     [ -z "$ESP_MONTAJE" ] && ESP_MONTAJE="/boot" ;;
            esac
        fi
    done

    if [ "$FIRMWARE_TYPE" = "UEFI" ] && [ -z "$ESP_MONTAJE" ]; then
        fatal "No hay ninguna partición EFI (FAT32) montada en /boot/efi ni en /boot"
    fi

    # ── Cómo se llega a la raíz al arrancar ────────────────────────────────────
    local raiz_luks="${MV_LUKS_DEV[MANUAL_K_RAIZ]}"
    local raiz_en_lv="${MV_EN_LV[MANUAL_K_RAIZ]}"
    local pvs_cifrados=${#MANUAL_PVS_LUKS_DEV[@]}

    if [ -n "$raiz_luks" ]; then
        # La raíz está dentro de un contenedor LUKS (sobre una partición o sobre un volumen lógico)
        if [ "$raiz_en_lv" = true ] && [ "$pvs_cifrados" -gt 0 ]; then
            fatal "Combinación no admitida: la raíz está cifrada dentro de un volumen lógico cuyo grupo también está en una partición cifrada. Cifra solo una de las dos capas."
        fi
        CRYPT_ROOT_UUID=$(uuid_de "$raiz_luks")
        CRYPT_ROOT_NOMBRE="${MV_LUKS_NOMBRE[MANUAL_K_RAIZ]}"
        CRYPT_ROOT_SOBRE_LVM="$raiz_en_lv"
        ROOT_DISPOSITIVO="/dev/mapper/$CRYPT_ROOT_NOMBRE"
    elif [ "$raiz_en_lv" = true ] && [ "$pvs_cifrados" -gt 0 ]; then
        # La raíz es un volumen lógico de un grupo que vive en una partición cifrada
        if [ ${#MANUAL_PVS[@]} -ne 1 ]; then
            fatal "Combinación no admitida: el grupo de volúmenes de la raíz usa varias particiones y alguna está cifrada. Al arrancar solo se puede descifrar una."
        fi
        CRYPT_ROOT_UUID=$(uuid_de "${MANUAL_PVS_LUKS_DEV[0]}")
        CRYPT_ROOT_NOMBRE="${MANUAL_PVS_LUKS_NOMBRE[0]}"
        CRYPT_ROOT_SOBRE_LVM=false
        ROOT_DISPOSITIVO="${MV_DEV[MANUAL_K_RAIZ]}"
    fi

    if [ -n "$ROOT_DISPOSITIVO" ] && [ -z "$CRYPT_ROOT_UUID" ]; then
        fatal "No se pudo obtener el UUID del contenedor cifrado de la raíz"
    fi

    # ── /etc/crypttab: todos los contenedores LUKS ─────────────────────────────
    # El de la raíz lo abre el initramfs; los demás los abre systemd al arrancar
    # (pide la clave; si es la misma que la de la raíz la reutiliza).
    local uuid
    for k in "${!MANUAL_LUKS_NOMBRES[@]}"; do
        uuid=$(uuid_de "${MANUAL_LUKS_BASES[k]}")
        if [ -n "$uuid" ]; then
            CRYPTTAB_LINEAS+=("${MANUAL_LUKS_NOMBRES[k]} UUID=$uuid none luks,discard")
        else
            aviso "No se pudo leer el UUID de ${MANUAL_LUKS_BASES[k]}: no se añade a crypttab"
        fi
    done
}

# =============================================================================
# FUNCIÓN PRINCIPAL: partition_manual
# =============================================================================
partition_manual() {
    titulo "Particionado manual: $SELECTED_DISK"

    disco_reiniciar_resultado

    _manual_leer
    _manual_adaptar_boot
    _manual_validar
    _manual_aplicar_tabla
    _manual_preparar_volumenes
    _manual_formatear
    _manual_montar
    _manual_resultado

    ok "Particionado manual completado"
    lsblk -o NAME,FSTYPE,SIZE,MOUNTPOINT "$SELECTED_DISK"
    pausa
}
