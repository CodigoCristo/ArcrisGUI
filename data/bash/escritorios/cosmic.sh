# ================================================================================================
# escritorios/cosmic.sh — Entorno de escritorio: COSMIC
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="COSMIC").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando COSMIC Desktop...${NC}"
install_pacman_chroot_with_retry "cosmic"
install_pacman_chroot_with_retry "power-profiles-daemon"
install_pacman_chroot_with_retry "cosmic-icon-theme"
install_pacman_chroot_with_retry "polkit-gnome"      # Autenticación gráfica
install_pacman_chroot_with_retry "gnome-keyring"
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "cosmic-greeter"
chroot /mnt /bin/bash -c "systemctl enable cosmic-greeter.service" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
