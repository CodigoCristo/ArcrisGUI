# ================================================================================================
# arranque/grub.sh — Gestor de arranque GRUB (UEFI y BIOS)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/05-arranque.sh cuando BOOTLOADER="grub").
# Necesita arranque/comun.sh.

titulo "Instalando GRUB ($FIRMWARE_TYPE)"

esencial install_pacman_chroot_with_retry "grub"
if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
    esencial install_pacman_chroot_with_retry "efibootmgr"
fi

GRUB_DEFAULT_FILE="/mnt/etc/default/grub"
[ -f "$GRUB_DEFAULT_FILE" ] || fatal "No existe /etc/default/grub después de instalar GRUB"

# ── /etc/default/grub ──────────────────────────────────────────────────────────
info "Configurando GRUB..."

# Parámetros que GRUB no averigua solo: cifrado, hibernación y zswap
GRUB_EXTRA=$(kernel_parametros_extra)
if [ -n "$GRUB_EXTRA" ]; then
    sed -i "s|^GRUB_CMDLINE_LINUX=.*|GRUB_CMDLINE_LINUX=\"${GRUB_EXTRA}\"|" "$GRUB_DEFAULT_FILE"
    ok "GRUB_CMDLINE_LINUX=\"$GRUB_EXTRA\""
fi

# Parámetros normales (sin "quiet", para ver los mensajes de arranque)
if [ -n "$ROOT_SUBVOLUMEN" ]; then
    GRUB_NORMALES="rootflags=subvol=$ROOT_SUBVOLUMEN loglevel=3"
else
    GRUB_NORMALES="loglevel=5"
fi
# Con Plymouth: «quiet splash» y menos mensajes, para que no tapen la animación
GRUB_PLYMOUTH=$(kernel_parametros_plymouth)
if [ -n "$GRUB_PLYMOUTH" ]; then
    GRUB_NORMALES="${GRUB_NORMALES/loglevel=5/loglevel=3} $GRUB_PLYMOUTH"
fi
sed -i "s|^GRUB_CMDLINE_LINUX_DEFAULT=.*|GRUB_CMDLINE_LINUX_DEFAULT=\"${GRUB_NORMALES}\"|" "$GRUB_DEFAULT_FILE"

# Módulos que GRUB carga antes de leer su configuración
# (los dos tipos de tabla: en BIOS con discos de más de 2TiB la tabla es GPT)
GRUB_MODULOS="part_gpt part_msdos"
fs_en_uso btrfs && GRUB_MODULOS="$GRUB_MODULOS btrfs"
fs_en_uso xfs   && GRUB_MODULOS="$GRUB_MODULOS xfs"
fs_en_uso ntfs  && GRUB_MODULOS="$GRUB_MODULOS ntfs"
if [ "$PARTITION_MODE" = "manual" ] && fs_en_uso fat32; then
    GRUB_MODULOS="$GRUB_MODULOS fat"
fi
[ "$USA_LVM" = true ] && GRUB_MODULOS="$GRUB_MODULOS lvm"
if [ -n "$CRYPT_ROOT_UUID" ]; then
    GRUB_MODULOS="$GRUB_MODULOS luks gcry_rijndael gcry_sha256 gcry_sha512"
    echo "GRUB_ENABLE_CRYPTODISK=y" >> "$GRUB_DEFAULT_FILE"
fi

sed -i '/^GRUB_PRELOAD_MODULES=/d' "$GRUB_DEFAULT_FILE"
echo "GRUB_PRELOAD_MODULES=\"$GRUB_MODULOS\"" >> "$GRUB_DEFAULT_FILE"
ok "Módulos de GRUB: $GRUB_MODULOS"

# ── Instalación ────────────────────────────────────────────────────────────────
if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
    info "Verificando la partición EFI en $ESP_MONTAJE..."
    if ! mountpoint -q "/mnt$ESP_MONTAJE"; then
        mount | grep "/mnt" || true
        lsblk "$SELECTED_DISK"
        fatal "La partición EFI no está montada en /mnt$ESP_MONTAJE"
    fi
    if [ ! -d "/sys/firmware/efi" ]; then
        fatal "El sistema no está en modo UEFI"
    fi

    # Cargador "por defecto" de la partición EFI (EFI/BOOT/BOOTX64.EFI): hace que el
    # disco arranque aunque el equipo pierda sus entradas de arranque. Solo se
    # escribe si no pisa el de otro sistema operativo.
    if arranque_puede_escribir_cargador_por_defecto; then
        info "Instalando GRUB en modo removible..."
        en_chroot "grub-install --target=x86_64-efi --efi-directory=$ESP_MONTAJE --removable --force --recheck" \
            || fatal "Falló la instalación de GRUB UEFI (modo removible)"
        ok "GRUB instalado en modo removible (/EFI/BOOT/bootx64.efi)"
    else
        aviso "La partición EFI ya tiene un cargador por defecto de otro sistema: no se sustituye"
    fi

    # Entrada propia en la NVRAM (/EFI/GRUB/grubx64.efi). grub-install sustituye
    # la entrada «GRUB» anterior; las de otros sistemas no se tocan.
    info "Instalando GRUB..."
    en_chroot "grub-install --target=x86_64-efi --efi-directory=$ESP_MONTAJE --bootloader-id=GRUB --force --recheck" \
        || fatal "Falló la instalación de GRUB UEFI"

    if [ ! -f "/mnt$ESP_MONTAJE/EFI/GRUB/grubx64.efi" ]; then
        fatal "No se creó /EFI/GRUB/grubx64.efi"
    fi
    ok "GRUB instalado con entrada NVRAM (/EFI/GRUB/grubx64.efi)"
else
    info "Instalando GRUB en el disco $SELECTED_DISK..."
    en_chroot "grub-install --target=i386-pc $SELECTED_DISK" \
        || fatal "Falló la instalación de GRUB BIOS"
fi

# Tema, entradas e iconos del menú (antes de generar grub.cfg, que los recoge)
# shellcheck disable=SC1091
source "$ARCRIS_DIR/arranque/grub-aspecto.sh"

info "Generando configuración de GRUB..."
en_chroot "grub-mkconfig -o /boot/grub/grub.cfg" || fatal "Falló la generación de grub.cfg"
[ -f "/mnt/boot/grub/grub.cfg" ] || fatal "No se creó /boot/grub/grub.cfg"

ok "GRUB instalado correctamente"

# ── Ayudante: actualizar GRUB a mano (por ejemplo después de un snapshot) ──────
cat > /mnt/usr/local/bin/grub-update << 'UPDATEGRUB'
#!/bin/bash
# Script para actualizar GRUB
echo "Actualizando GRUB..."
grub-mkconfig -o /boot/grub/grub.cfg
echo "✓ GRUB actualizado"
UPDATEGRUB
chmod +x /mnt/usr/local/bin/grub-update
ok "Script helper creado: /usr/local/bin/grub-update"
pausa
