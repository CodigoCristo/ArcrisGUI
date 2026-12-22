# ================================================================================================
# arranque/limine.sh — Gestor de arranque Limine (UEFI y BIOS)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/05-arranque.sh cuando BOOTLOADER="limine").
# Necesita arranque/comun.sh.
#
# Requisito (lo comprueba pasos/05-arranque.sh): /boot es una partición FAT32,
# porque Limine solo lee FAT. En UEFI es la propia partición EFI; en BIOS, la
# partición /boot que crea el particionado automático cuando se elige Limine.

titulo "Instalando Limine ($FIRMWARE_TYPE)"

esencial install_pacman_chroot_with_retry "limine"

LIMINE_ORIGEN="/mnt/usr/share/limine"
[ -d "$LIMINE_ORIGEN" ] || fatal "No existe /usr/share/limine después de instalar Limine"

# ── Configuración ──────────────────────────────────────────────────────────────
# Se guarda en /boot/limine/limine.conf, uno de los sitios donde Limine la busca.
# "boot():" es la partición desde la que Limine leyó su configuración (/boot).
LIMINE_PARAMETROS=$(kernel_parametros_completos)
LIMINE_UCODE=$(arranque_microcodigo)

mkdir -p /mnt/boot/limine
{
    echo "timeout: 5"
    echo ""
    echo "/Arcris Linux"
    echo "    protocol: linux"
    echo "    path: boot():/vmlinuz-$SELECTED_KERNEL"
    echo "    cmdline: $LIMINE_PARAMETROS"
    [ -n "$LIMINE_UCODE" ] && echo "    module_path: boot():/$LIMINE_UCODE"
    echo "    module_path: boot():/initramfs-$SELECTED_KERNEL.img"

    if [ -f "/mnt/boot/initramfs-$SELECTED_KERNEL-fallback.img" ]; then
        echo ""
        echo "/Arcris Linux (reserva)"
        echo "    protocol: linux"
        echo "    path: boot():/vmlinuz-$SELECTED_KERNEL"
        echo "    cmdline: $LIMINE_PARAMETROS"
        [ -n "$LIMINE_UCODE" ] && echo "    module_path: boot():/$LIMINE_UCODE"
        echo "    module_path: boot():/initramfs-$SELECTED_KERNEL-fallback.img"
    fi
} > /mnt/boot/limine/limine.conf

ok "Configuración creada en /boot/limine/limine.conf:"
cat /mnt/boot/limine/limine.conf

# ── Instalación ────────────────────────────────────────────────────────────────
if [ "$FIRMWARE_TYPE" = "UEFI" ]; then
    install_pacman_chroot_with_retry "efibootmgr"

    [ -f "$LIMINE_ORIGEN/BOOTX64.EFI" ] || fatal "Limine no trae BOOTX64.EFI"

    mkdir -p "/mnt$ESP_MONTAJE/EFI/limine"
    esencial cp "$LIMINE_ORIGEN/BOOTX64.EFI" "/mnt$ESP_MONTAJE/EFI/limine/BOOTX64.EFI"
    ok "Limine copiado a EFI/limine"

    # Cargador por defecto de la partición EFI, si no pisa el de otro sistema
    if arranque_puede_escribir_cargador_por_defecto; then
        mkdir -p "/mnt$ESP_MONTAJE/EFI/BOOT"
        cp "$LIMINE_ORIGEN/BOOTX64.EFI" "/mnt$ESP_MONTAJE/EFI/BOOT/BOOTX64.EFI"
        ok "Limine copiado también como cargador por defecto (EFI/BOOT)"
    fi

    arranque_crear_entrada_uefi "Arcris Linux (Limine)" '\EFI\limine\BOOTX64.EFI'
else
    [ -f "$LIMINE_ORIGEN/limine-bios.sys" ] || fatal "Limine no trae limine-bios.sys"

    esencial cp "$LIMINE_ORIGEN/limine-bios.sys" /mnt/boot/limine/limine-bios.sys
    en_chroot "limine bios-install $SELECTED_DISK" || fatal "Falló limine bios-install en $SELECTED_DISK"
    ok "Limine instalado en el sector de arranque de $SELECTED_DISK"
fi

ok "Limine instalado correctamente"
aviso "Limine no se actualiza solo: tras actualizar el paquete limine hay que volver a copiar sus archivos a /boot"
pausa
