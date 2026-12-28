# ================================================================================================
# escritorios/lxqt.sh — Entorno de escritorio: LXQt
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="LXQT").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando LXQt Desktop...${NC}"
# Soporte Xorg
install_pacman_chroot_with_retry "xorg-server"
install_pacman_chroot_with_retry "xorg-xinit"
install_pacman_chroot_with_retry "xorg-xauth"
install_pacman_chroot_with_retry "xf86-input-libinput"
# Soporte Wayland
install_pacman_chroot_with_retry "wayland"
install_pacman_chroot_with_retry "labwc"
install_pacman_chroot_with_retry "xdg-desktop-portal"
install_pacman_chroot_with_retry "xdg-desktop-portal-wlr"
install_pacman_chroot_with_retry "layer-shell-qt"
install_pacman_chroot_with_retry "qtxdg-tools"
# LXQt grupo completo (paquetes oficiales)
install_pacman_chroot_with_retry "lxqt"
install_pacman_chroot_with_retry "lxqt-wayland-session"
install_pacman_chroot_with_retry "lxqt-menu-data"
install_pacman_chroot_with_retry "breeze-icons"
# Utilidades del sistema
install_pacman_chroot_with_retry "xss-lock"              # Activador de bloqueo
install_pacman_chroot_with_retry "slock"                 # Bloqueador
install_yay_chroot_with_retry "nm-tray"
# Display manager
install_pacman_chroot_with_retry "sddm"
chroot /mnt /bin/bash -c "systemctl enable sddm"
