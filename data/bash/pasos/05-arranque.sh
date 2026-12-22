# ================================================================================================
# Paso 5 — Gestor de arranque
# ================================================================================================
# Se ejecuta al cargarse.
#
# BOOTLOADER (elegido en Extras): grub | refind | systemd-boot | limine
# Cada gestor tiene su archivo en arranque/. Si el elegido no puede funcionar en
# este equipo o con este particionado, se instala GRUB y se avisa.

# shellcheck disable=SC1091
source "$ARCRIS_DIR/arranque/comun.sh"

ARRANQUE="$BOOTLOADER"

case "$ARRANQUE" in
    grub|refind|systemd-boot|limine) ;;
    *)
        aviso "Gestor de arranque no reconocido '$ARRANQUE': se usará GRUB"
        ARRANQUE="grub"
        ;;
esac

# rEFInd y systemd-boot solo existen para UEFI
if [ "$FIRMWARE_TYPE" != "UEFI" ]; then
    case "$ARRANQUE" in
        refind|systemd-boot)
            aviso "$ARRANQUE solo funciona en equipos UEFI y este arranca en modo BIOS: se usará GRUB"
            ARRANQUE="grub"
            ;;
    esac
fi

# systemd-boot y Limine solo leen kernels de una partición FAT montada en /boot
case "$ARRANQUE" in
    systemd-boot|limine)
        _boot_fs=""
        mountpoint -q /mnt/boot && _boot_fs=$(findmnt -no FSTYPE /mnt/boot)
        if [ "$_boot_fs" != "vfat" ]; then
            aviso "$ARRANQUE necesita que /boot sea una partición FAT32 y aquí no lo es: se usará GRUB"
            ARRANQUE="grub"
        elif [ "$FIRMWARE_TYPE" = "UEFI" ] && [ "$ESP_MONTAJE" != "/boot" ]; then
            aviso "$ARRANQUE necesita la partición EFI montada en /boot: se usará GRUB"
            ARRANQUE="grub"
        fi
        unset _boot_fs
        ;;
esac

# A partir de aquí BOOTLOADER es el gestor que de verdad se instala
BOOTLOADER="$ARRANQUE"
info "Gestor de arranque: $BOOTLOADER"

# shellcheck disable=SC1090
source "$ARCRIS_DIR/arranque/$BOOTLOADER.sh"

# Otros sistemas operativos en el menú (os-prober es una función de GRUB;
# rEFInd los detecta él solo en cada arranque)
if [ "$BOOTLOADER" = "grub" ]; then
    # shellcheck disable=SC1091
    source "$ARCRIS_DIR/arranque/otros-sistemas.sh"
else
    info "La detección de otros sistemas con os-prober solo aplica a GRUB"
fi

# Snapshots y mantenimiento de BTRFS (necesita el gestor de arranque ya instalado)
if [ -n "$ROOT_SUBVOLUMEN" ]; then
    configurar_btrfs
fi
