# ================================================================================================
# escritorios/cinnamon.sh — Entorno de escritorio: Cinnamon
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="CINNAMON").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando Cinnamon Desktop...${NC}"
install_pacman_chroot_with_retry "cinnamon"
install_pacman_chroot_with_retry "cinnamon-translations"
install_pacman_chroot_with_retry "engrampa"
install_pacman_chroot_with_retry "gvfs-smb"
install_yay_chroot_with_retry "bibata-cursor-theme"
install_pacman_chroot_with_retry "hicolor-icon-theme"
install_yay_chroot_with_retry "mint-backgrounds"
install_yay_chroot_with_retry "mint-themes"
install_yay_chroot_with_retry "mint-x-icons"
install_yay_chroot_with_retry "mint-y-icons"
install_yay_chroot_with_retry "mintlocale"
install_pacman_chroot_with_retry "cinnamon-control-center"
install_pacman_chroot_with_retry "xed"
install_pacman_chroot_with_retry "loupe"
install_pacman_chroot_with_retry "showtime"
install_pacman_chroot_with_retry "papers"
install_pacman_chroot_with_retry "gnome-console"
install_pacman_chroot_with_retry "gnome-screenshot"
install_pacman_chroot_with_retry "polkit-gnome"      # Autenticación gráfica
install_pacman_chroot_with_retry "gnome-keyring"
install_pacman_chroot_with_retry "lightdm"
install_pacman_chroot_with_retry "lightdm-slick-greeter"
configurar_lightdm_slick
install_pacman_chroot_with_retry "accountsservice"
install_pacman_chroot_with_retry "mugshot"
chroot /mnt /bin/bash -c "systemctl enable lightdm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
