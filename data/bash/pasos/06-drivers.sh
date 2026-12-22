# ================================================================================================
# Paso 6 — Drivers y red
# ================================================================================================
# Se ejecuta al cargarse. Cada driver tiene su archivo en drivers/.

# shellcheck disable=SC1091
{
    source "$ARCRIS_DIR/drivers/video.sh"
    source "$ARCRIS_DIR/drivers/audio.sh"
    source "$ARCRIS_DIR/drivers/wifi.sh"
    source "$ARCRIS_DIR/drivers/bluetooth.sh"
}

# ── Red ────────────────────────────────────────────────────────────────────────
titulo "Instalando herramientas de red"
install_pacman_chroot_with_retry "dhcp"
install_pacman_chroot_with_retry "dhcpcd"
install_pacman_chroot_with_retry "dhclient"
install_pacman_chroot_with_retry "networkmanager"
install_pacman_chroot_with_retry "wpa_supplicant"

# Solo NetworkManager gestiona la red. dhcpcd queda instalado pero sin activar:
# los dos a la vez se pisan al pedir dirección.
activar_servicio "NetworkManager"

# Hora por internet (timedatectl set-ntp no funciona dentro de chroot)
activar_servicio "systemd-timesyncd.service"
pausa
