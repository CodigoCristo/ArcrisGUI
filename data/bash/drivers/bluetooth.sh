# ================================================================================================
# drivers/bluetooth.sh — Bluetooth según DRIVER_BLUETOOTH
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/06-drivers.sh).
#
# DRIVER_BLUETOOTH: Ninguno | bluetoothctl (terminal) | blueman (Graphical)
titulo "Instalando drivers de Bluetooth: $DRIVER_BLUETOOTH"

case "$DRIVER_BLUETOOTH" in
    "Ninguno")
        echo "Sin soporte Bluetooth"
        ;;
    "bluetoothctl (terminal)")
        install_pacman_chroot_with_retry "bluez"
        install_pacman_chroot_with_retry "bluez-utils"
        chroot /mnt /bin/bash -c "systemctl enable bluetooth" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
        ;;
    "blueman (Graphical)")
        install_pacman_chroot_with_retry "bluez"
        install_pacman_chroot_with_retry "bluez-utils"
        install_pacman_chroot_with_retry "blueman"
        chroot /mnt /bin/bash -c "systemctl enable bluetooth" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
        ;;
esac
