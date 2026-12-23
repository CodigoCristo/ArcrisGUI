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
"Arch Linux"                 "${REFIND_PARAMETROS}${REFIND_INITRD}"
"Arch Linux (solo terminal)" "${REFIND_PARAMETROS}${REFIND_INITRD} systemd.unit=multi-user.target"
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

# ── Aspecto ────────────────────────────────────────────────────────────────────
# El tema de Arcris viene en dos tamaños (config/refind): rEFInd no agranda los
# iconos ni la letra con la resolución, así que para pantallas de 2K hay una
# carpeta con todo más grande. Se copia a themes/arcris, dentro de la carpeta de
# rEFInd, y se activa con una línea «include» al final de refind.conf.
# Es decoración: si algo falla se avisa y rEFInd queda con su aspecto de serie.
REFIND_TEMAS="$ARCRIS_CONFIG/refind"
REFIND_TEMA_VARIANTE="arcris-1080p"
if read -r _ancho _alto < <(arranque_pantalla); then
    info "Pantalla detectada: ${_ancho}x${_alto}"
    [ "$_alto" -ge 1440 ] && REFIND_TEMA_VARIANTE="arcris-2k"
else
    info "No se pudo leer la resolución de la pantalla: se usa el tema de 1080p"
fi
unset _ancho _alto

if [ -f "$REFIND_TEMAS/$REFIND_TEMA_VARIANTE/theme.conf" ]; then
    # En EFI/refind y, si rEFInd también quedó como cargador por defecto, en EFI/BOOT
    for _dir in "$REFIND_DIR" "/mnt$ESP_MONTAJE/EFI/BOOT"; do
        [ -f "$_dir/refind.conf" ] || continue

        rm -rf "$_dir/themes/arcris"
        mkdir -p "$_dir/themes"
        if cp -r "$REFIND_TEMAS/$REFIND_TEMA_VARIANTE" "$_dir/themes/arcris"; then
            if ! grep -q '^include themes/arcris/theme.conf' "$_dir/refind.conf"; then
                echo "include themes/arcris/theme.conf" >> "$_dir/refind.conf"
            fi
            ok "Tema de rEFInd: $REFIND_TEMA_VARIANTE (en ${_dir#/mnt}/themes/arcris)"
        else
            rm -rf "$_dir/themes/arcris"
            aviso "No se pudo copiar el tema de rEFInd a ${_dir#/mnt}: queda con su aspecto de serie"
        fi
    done
    unset _dir

    # Icono del kernel. rEFInd usa como icono una imagen con el mismo nombre que
    # el kernel, a su lado. Sin ella, cuando /boot es la partición EFI no puede
    # saber que es Arch y pone el icono genérico de Linux.
    if [ -f "/mnt/boot/vmlinuz-$SELECTED_KERNEL" ]; then
        if cp "$REFIND_TEMAS/$REFIND_TEMA_VARIANTE/icons/os_arch.png" "/mnt/boot/vmlinuz-$SELECTED_KERNEL.png"; then
            ok "Icono de Arch puesto al kernel (/boot/vmlinuz-$SELECTED_KERNEL.png)"
        else
            aviso "No se pudo poner el icono de Arch al kernel: rEFInd mostrará el genérico de Linux"
        fi
    fi
else
    aviso "No se encontró el tema de rEFInd en $REFIND_TEMAS/$REFIND_TEMA_VARIANTE: queda con su aspecto de serie"
fi

ok "rEFInd instalado correctamente"
pausa
