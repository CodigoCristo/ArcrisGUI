# ================================================================================================
# arranque/refind.sh — Gestor de arranque rEFInd (solo UEFI)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/05-arranque.sh cuando BOOTLOADER="refind").
# Necesita arranque/comun.sh.
#
# rEFInd busca los kernels él solo en cada arranque. Sabe leer ext4 y btrfs con
# sus propios controladores, así que funciona tanto si /boot está en la partición
# EFI como si está dentro de la raíz.

titulo "Instalando rEFInd"

esencial install_pacman_chroot_with_retry "refind"
install_pacman_chroot_with_retry "efibootmgr"

mountpoint -q "/mnt$ESP_MONTAJE" || fatal "La partición EFI no está montada en /mnt$ESP_MONTAJE"

# refind-install copia rEFInd a EFI/refind, instala el controlador del sistema de
# archivos donde están los kernels y crea la entrada en la NVRAM.
en_chroot "refind-install" || fatal "Falló refind-install"

REFIND_DIR="/mnt$ESP_MONTAJE/EFI/refind"
[ -d "$REFIND_DIR" ] || fatal "No se creó EFI/refind en la partición EFI"

# Cargador por defecto de la partición EFI, si no pisa el de otro sistema
if arranque_puede_escribir_cargador_por_defecto && [ -f "$REFIND_DIR/refind_x64.efi" ]; then
    mkdir -p "/mnt$ESP_MONTAJE/EFI/BOOT"
    cp -r "$REFIND_DIR/." "/mnt$ESP_MONTAJE/EFI/BOOT/"
    cp "$REFIND_DIR/refind_x64.efi" "/mnt$ESP_MONTAJE/EFI/BOOT/BOOTX64.EFI"
    ok "rEFInd copiado también como cargador por defecto (EFI/BOOT)"
fi

# ── Parámetros del kernel ──────────────────────────────────────────────────────
# refind-install, dentro de chroot, escribe los parámetros del LiveCD: se
# sustituyen por los del sistema instalado.
REFIND_PARAMETROS=$(kernel_parametros_completos)
REFIND_UCODE=$(arranque_microcodigo)
REFIND_INITRD=""
if [ -n "$REFIND_UCODE" ]; then
    # Con microcódigo hay que nombrar a mano los dos initrd, en este orden
    if mountpoint -q /mnt/boot; then
        REFIND_INITRD=" initrd=\\$REFIND_UCODE initrd=\\initramfs-%v.img"
    else
        REFIND_INITRD=" initrd=\\boot\\$REFIND_UCODE initrd=\\boot\\initramfs-%v.img"
    fi
fi

cat > /mnt/boot/refind_linux.conf << EOF
"Arcris Linux"                 "${REFIND_PARAMETROS}${REFIND_INITRD}"
"Arcris Linux (solo terminal)" "${REFIND_PARAMETROS}${REFIND_INITRD} systemd.unit=multi-user.target"
EOF
ok "Parámetros del kernel escritos en /boot/refind_linux.conf"
cat /mnt/boot/refind_linux.conf

# ── refind.conf ────────────────────────────────────────────────────────────────
for _conf in "$REFIND_DIR/refind.conf" "/mnt$ESP_MONTAJE/EFI/BOOT/refind.conf"; do
    [ -f "$_conf" ] || continue

    # Para que empareje cada kernel de Arch (vmlinuz-linux-zen…) con su initramfs
    if ! grep -q '^extra_kernel_version_strings' "$_conf"; then
        echo "extra_kernel_version_strings linux-hardened,linux-rt-lts,linux-zen,linux-lts,linux-rt,linux" >> "$_conf"
    fi

    # Raíz btrfs con /boot dentro del subvolumen @: decirle dónde buscar
    if [ -n "$ROOT_SUBVOLUMEN" ] && ! mountpoint -q /mnt/boot; then
        if ! grep -q '^also_scan_dirs' "$_conf"; then
            echo "also_scan_dirs +,$ROOT_SUBVOLUMEN/boot" >> "$_conf"
        fi
    fi
done
unset _conf

ok "rEFInd instalado correctamente"
pausa
