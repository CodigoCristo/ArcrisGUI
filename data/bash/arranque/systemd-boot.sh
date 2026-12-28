# ================================================================================================
# arranque/systemd-boot.sh — Gestor de arranque systemd-boot (solo UEFI)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/05-arranque.sh cuando BOOTLOADER="systemd-boot").
# Necesita arranque/comun.sh.
#
# Requisito (lo comprueba pasos/05-arranque.sh): la partición EFI está montada en
# /boot, porque systemd-boot solo lee kernels de una partición FAT.

titulo "Instalando systemd-boot"

install_pacman_chroot_with_retry "efibootmgr"

# bootctl copia el cargador a EFI/systemd y a EFI/BOOT, y crea la entrada en la NVRAM.
# Dentro de chroot puede no tocar la NVRAM: por eso luego se comprueba y se crea a mano.
if en_chroot "bootctl --esp-path=/boot install"; then
    ok "bootctl install terminó bien"
else
    aviso "bootctl install falló: se copia el cargador a mano"
    mkdir -p /mnt/boot/EFI/systemd
    esencial cp /mnt/usr/lib/systemd/boot/efi/systemd-bootx64.efi /mnt/boot/EFI/systemd/systemd-bootx64.efi
    if arranque_puede_escribir_cargador_por_defecto; then
        mkdir -p /mnt/boot/EFI/BOOT
        cp /mnt/usr/lib/systemd/boot/efi/systemd-bootx64.efi /mnt/boot/EFI/BOOT/BOOTX64.EFI
    fi
fi

[ -f /mnt/boot/EFI/systemd/systemd-bootx64.efi ] || fatal "No se instaló systemd-boot en la partición EFI"

arranque_crear_entrada_uefi "Linux Boot Manager" '\EFI\systemd\systemd-bootx64.efi'

# ── Configuración ──────────────────────────────────────────────────────────────
SDBOOT_PARAMETROS=$(kernel_parametros_completos)
SDBOOT_UCODE=$(arranque_microcodigo)

mkdir -p /mnt/boot/loader/entries

# systemd-boot no tiene temas (es un menú de texto con colores fijos); lo que se
# elige es cómo se comporta:
#   timeout 5           el menú espera 5 segundos
#   console-mode auto   systemd-boot elige el tamaño del texto ("max" deja la
#                       letra diminuta en pantallas de mucha resolución)
#   auto-reboot / auto-poweroff   añaden al menú «Reboot The System» y
#                       «Power Off The System»
cat > /mnt/boot/loader/loader.conf << EOF
default  arch.conf
timeout  5
console-mode auto
editor   no
auto-reboot   yes
auto-poweroff yes
EOF

{
    echo "title   Arch Linux"
    echo "linux   /vmlinuz-$SELECTED_KERNEL"
    [ -n "$SDBOOT_UCODE" ] && echo "initrd  /$SDBOOT_UCODE"
    echo "initrd  /initramfs-$SELECTED_KERNEL.img"
    echo "options $SDBOOT_PARAMETROS"
} > /mnt/boot/loader/entries/arch.conf

# Entrada de reserva, solo si mkinitcpio generó la imagen "fallback"
if [ -f "/mnt/boot/initramfs-$SELECTED_KERNEL-fallback.img" ]; then
    {
        echo "title   Arch Linux (reserva)"
        echo "linux   /vmlinuz-$SELECTED_KERNEL"
        [ -n "$SDBOOT_UCODE" ] && echo "initrd  /$SDBOOT_UCODE"
        echo "initrd  /initramfs-$SELECTED_KERNEL-fallback.img"
        echo "options $SDBOOT_PARAMETROS"
    } > /mnt/boot/loader/entries/arch-fallback.conf
fi

ok "Entrada de arranque creada:"
cat /mnt/boot/loader/entries/arch.conf

# Mantener el cargador al día cuando se actualice systemd
en_chroot "systemctl enable systemd-boot-update.service" || aviso "No se pudo activar systemd-boot-update.service"

ok "systemd-boot instalado correctamente"
pausa
