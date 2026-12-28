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

mkdir -p /mnt/boot/limine

# ── Aspecto ────────────────────────────────────────────────────────────────────
# Limine dibuja el menú con una terminal de texto (no tiene iconos): lo que se
# cambia es el fondo, los colores y el título. Viene en config/limine/arcris:
#   aspecto.conf   opciones que van al principio de limine.conf
#   fondo.png      fondo; se copia junto a limine.conf
# Es decoración: si falta o no se puede copiar, se avisa y el menú queda de serie.
LIMINE_ASPECTO="$ARCRIS_CONFIG/limine/arcris"
LIMINE_CON_ASPECTO=false
if [ -f "$LIMINE_ASPECTO/aspecto.conf" ] && [ -f "$LIMINE_ASPECTO/fondo.png" ]; then
    if cp "$LIMINE_ASPECTO/fondo.png" /mnt/boot/limine/fondo.png; then
        LIMINE_CON_ASPECTO=true
        ok "Aspecto de Limine copiado a /boot/limine"
    else
        rm -f /mnt/boot/limine/fondo.png
        aviso "No se pudo copiar el fondo de Limine: el menú tendrá el aspecto de serie"
    fi
else
    aviso "No se encontró el aspecto de Limine en $LIMINE_ASPECTO: el menú tendrá el aspecto de serie"
fi

# ── Configuración ──────────────────────────────────────────────────────────────
# Se guarda en /boot/limine/limine.conf, uno de los sitios donde Limine la busca.
# "boot():" es la partición desde la que Limine leyó su configuración (/boot).
# Las opciones generales (tiempo de espera y aspecto) tienen que ir antes de la
# primera entrada del menú.
LIMINE_PARAMETROS=$(kernel_parametros_completos)
LIMINE_UCODE=$(arranque_microcodigo)

{
    echo "timeout: 5"
    if [ "$LIMINE_CON_ASPECTO" = true ]; then
        echo ""
        cat "$LIMINE_ASPECTO/aspecto.conf"
    fi
    echo ""
    echo "/Arch Linux"
    echo "    comment: Kernel $SELECTED_KERNEL"
    echo "    protocol: linux"
    echo "    path: boot():/vmlinuz-$SELECTED_KERNEL"
    echo "    cmdline: $LIMINE_PARAMETROS"
    [ -n "$LIMINE_UCODE" ] && echo "    module_path: boot():/$LIMINE_UCODE"
    echo "    module_path: boot():/initramfs-$SELECTED_KERNEL.img"

    if [ -f "/mnt/boot/initramfs-$SELECTED_KERNEL-fallback.img" ]; then
        echo ""
        echo "/Arch Linux (reserva)"
        echo "    comment: Kernel $SELECTED_KERNEL, con la imagen de reserva"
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

    arranque_crear_entrada_uefi "Arch Linux (Limine)" '\EFI\limine\BOOTX64.EFI'
else
    [ -f "$LIMINE_ORIGEN/limine-bios.sys" ] || fatal "Limine no trae limine-bios.sys"

    esencial cp "$LIMINE_ORIGEN/limine-bios.sys" /mnt/boot/limine/limine-bios.sys
    en_chroot "limine bios-install $SELECTED_DISK" || fatal "Falló limine bios-install en $SELECTED_DISK"
    ok "Limine instalado en el sector de arranque de $SELECTED_DISK"
fi

ok "Limine instalado correctamente"
aviso "Limine no se actualiza solo: tras actualizar el paquete limine hay que volver a copiar sus archivos a /boot"
pausa
