# ================================================================================================
# lib/chroot.sh — Montajes de chroot, sudo temporal y limpieza al salir
# ================================================================================================
# Solo define funciones; no hace nada al cargarse.

# Monta /proc, /sys, /dev y /run dentro de /mnt para poder trabajar con chroot.
setup_chroot_mounts() {
    info "Configurando montajes para chroot..."
    mount --types proc /proc /mnt/proc
    mount --rbind /sys /mnt/sys
    mount --make-rslave /mnt/sys
    mount --rbind /dev /mnt/dev
    mount --make-rslave /mnt/dev
    mount --bind /run /mnt/run
    mount --make-slave /mnt/run

    # Montar efivarfs en modo escritura para que el gestor de arranque pueda escribir entradas NVRAM
    if [ -d /sys/firmware/efi/efivars ]; then
        # Desmontar el bind que dejó --rbind (puede estar read-only) y remontar como efivarfs rw
        umount /mnt/sys/firmware/efi/efivars 2>/dev/null || true
        mkdir -p /mnt/sys/firmware/efi/efivars
        mount -t efivarfs efivarfs /mnt/sys/firmware/efi/efivars || {
            aviso "No se pudo montar efivarfs en modo escritura"
        }
    fi
    cp /etc/resolv.conf /mnt/etc/
    ok "Montajes para chroot configurados"
}

# Quita los montajes de chroot. No falla si no existen.
cleanup_chroot_mounts() {
    info "Limpiando montajes de chroot..."
    umount -l /mnt/sys/firmware/efi/efivars 2>/dev/null || true
    umount -l /mnt/run 2>/dev/null || true
    umount -l /mnt/dev 2>/dev/null || true
    umount -l /mnt/sys 2>/dev/null || true
    umount -l /mnt/proc 2>/dev/null || true
    ok "Montajes de chroot limpiados"
}

# ------------------------------------------------------------------------------------------------
# sudo sin contraseña mientras dura la instalación
# ------------------------------------------------------------------------------------------------
# yay y makepkg se ejecutan como el usuario nuevo y necesitan sudo sin contraseña.
# El permiso vive en un archivo aparte (/etc/sudoers.d/temp-install) que se borra
# al terminar, también si la instalación aborta (ver al_salir).

sudo_temporal_activar() {
    mkdir -p /mnt/etc/sudoers.d
    {
        echo "# Configuración temporal para la instalación (se borra al terminar)"
        echo "$USER ALL=(ALL:ALL) NOPASSWD: ALL"
        echo "%wheel ALL=(ALL:ALL) NOPASSWD: ALL"
    } > /mnt/etc/sudoers.d/temp-install
    chmod 440 /mnt/etc/sudoers.d/temp-install
    ok "sudo sin contraseña activado solo durante la instalación"
}

sudo_temporal_revertir() {
    if [ -f /mnt/etc/sudoers.d/temp-install ]; then
        rm -f /mnt/etc/sudoers.d/temp-install
        ok "sudo temporal eliminado"
    fi
}

# Deja sudo como debe quedar en el sistema instalado: el grupo wheel puede usar
# sudo CON contraseña.
sudo_configurar_definitivo() {
    info "Configurando grupo wheel en sudoers..."

    if grep -q '^%wheel.*NOPASSWD.*ALL' /mnt/etc/sudoers 2>/dev/null; then
        sed -i 's/^%wheel.*NOPASSWD.*ALL$/%wheel ALL=(ALL) ALL/' /mnt/etc/sudoers
        ok "Grupo wheel cambiado a modo normal (con contraseña)"
    elif grep -q '^%wheel.*ALL.*ALL' /mnt/etc/sudoers 2>/dev/null; then
        ok "El grupo wheel ya puede usar sudo con contraseña"
    else
        cp "$ARCRIS_DATOS/sudoers" /mnt/etc/sudoers
        ok "sudoers del instalador copiado (grupo wheel con contraseña)"
    fi

    # Mostrar asteriscos al escribir la contraseña de sudo
    if ! grep -q '^Defaults pwfeedback' /mnt/etc/sudoers 2>/dev/null; then
        echo "Defaults pwfeedback" >> /mnt/etc/sudoers
    fi
}

# ------------------------------------------------------------------------------------------------
# Al salir (bien o mal)
# ------------------------------------------------------------------------------------------------
# install.sh la registra con: trap al_salir EXIT
al_salir() {
    local codigo=$?

    # El sudo sin contraseña no debe quedarse nunca en el sistema instalado
    sudo_temporal_revertir

    # La clave de cifrado en claro no debe quedar en el LiveCD
    rm -f /tmp/arcris_luks_clave 2>/dev/null || true

    if [ "$codigo" -ne 0 ]; then
        echo ""
        if [ "${ARCRIS_PASO_ACTUAL:-0}" -ge 1 ]; then
            error "La instalación terminó con errores en el paso $ARCRIS_PASO_ACTUAL: ${ARCRIS_PASOS[$((ARCRIS_PASO_ACTUAL - 1))]}"
        else
            error "La instalación terminó con errores antes de empezar el primer paso."
        fi
        info "El disco queda montado en /mnt por si quieres revisarlo."
        info "Al volver a instalar se desmonta y se limpia solo."
        if [ ${#PAQUETES_FALLIDOS[@]} -gt 0 ]; then
            mostrar_paquetes_fallidos || true
        fi
    fi
}
