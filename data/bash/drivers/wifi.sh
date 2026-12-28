# ================================================================================================
# drivers/wifi.sh — Drivers de WiFi según DRIVER_WIFI
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/06-drivers.sh).
#
# DRIVER_WIFI: Ninguno | Open Source | broadcom-wl | Realtek
# (broadcom-wl es el nombre de la opción; el paquete que se instala es broadcom-wl-dkms)
titulo "Instalando drivers de WiFi: $DRIVER_WIFI"

case "$DRIVER_WIFI" in
    "Ninguno")
        echo "Sin drivers de WiFi"
        ;;
    "Open Source")
        install_pacman_chroot_with_retry "wpa_supplicant"
        install_pacman_chroot_with_retry "wireless_tools"
        install_pacman_chroot_with_retry "iw"
        ;;
    "broadcom-wl")
        install_pacman_chroot_with_retry "wpa_supplicant"
        install_pacman_chroot_with_retry "wireless_tools"
        install_pacman_chroot_with_retry "iw"
        install_pacman_chroot_with_retry "broadcom-wl-dkms"
        ;;
    "Realtek")
        install_pacman_chroot_with_retry "wpa_supplicant"
        install_pacman_chroot_with_retry "wireless_tools"
        install_pacman_chroot_with_retry "iw"
        install_yay_chroot_with_retry "rtl8821cu-dkms-git"
        install_yay_chroot_with_retry "rtl8821ce-dkms-git"
        install_yay_chroot_with_retry "rtw88-dkms-git"
        ;;
esac
