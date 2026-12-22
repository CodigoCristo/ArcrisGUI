# ================================================================================================
# escritorios/cutefish.sh — Entorno de escritorio: Cutefish
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="CUTEFISH").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando CUTEFISH Desktop...${NC}"
install_yay_chroot_with_retry "cutefish-meta"            # Cutefish ya no está en los repositorios oficiales: viene de AUR
install_pacman_chroot_with_retry "polkit-kde-agent"
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "sddm"
install_pacman_chroot_with_retry "sddm-kcm"
chroot /mnt /bin/bash -c "systemctl enable sddm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
