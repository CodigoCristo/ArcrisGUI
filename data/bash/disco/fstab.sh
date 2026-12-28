# ================================================================================================
# disco/fstab.sh — Genera /etc/fstab del sistema instalado y lo comprueba
# ================================================================================================
# Solo define funciones; no hace nada al cargarse.

generar_fstab() {
    titulo "Generando fstab con genfstab -U"

    if ! genfstab -U /mnt > /mnt/etc/fstab; then
        fatal "genfstab no pudo generar /etc/fstab"
    fi

    # Prioridad de la swap en disco: 10, por debajo de zram (que usa 100)
    if grep -q "swap" /mnt/etc/fstab; then
        info "Configurando prioridad del swap tradicional a 10..."
        sed -i 's/\(.*swap.*defaults\)\(.*0.*0\)/\1,pri=10\2/' /mnt/etc/fstab
    fi

    ok "fstab generado"
    echo ""
    cat /mnt/etc/fstab
    echo ""

    # Comprobar que toda swap que aparece en fstab existe de verdad
    info "Comprobando fstab..."
    local line swap_uuid swap_device
    while IFS= read -r line; do
        if [[ "$line" =~ ^UUID=.*[[:space:]].*[[:space:]]swap ]]; then
            swap_uuid=$(echo "$line" | grep -o 'UUID=[a-fA-F0-9-]*' | cut -d'=' -f2)
            if [ -n "$swap_uuid" ] && ! blkid | grep -q "$swap_uuid"; then
                fatal "La swap con UUID $swap_uuid aparece en fstab pero no existe en el sistema"
            fi
        elif [[ "$line" =~ ^/dev/.*[[:space:]].*[[:space:]]swap ]]; then
            swap_device=$(echo "$line" | awk '{print $1}')
            if [ -n "$swap_device" ] && [ ! -b "$swap_device" ]; then
                fatal "El dispositivo de swap $swap_device aparece en fstab pero no existe"
            fi
        fi
    done < /mnt/etc/fstab

    if en_chroot "mount -a --fake" 2>/dev/null; then
        ok "fstab válido"
    else
        aviso "mount -a --fake encontró algo raro en fstab; se continúa"
    fi

    pausa
}
