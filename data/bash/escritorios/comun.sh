# ================================================================================================
# escritorios/comun.sh — Lo que comparten los entornos de escritorio, y el gestor de inicio
# ================================================================================================
# Solo define funciones; no hace nada al cargarse. Lo carga pasos/07-escritorio.sh.

# Base gráfica común a todos los entornos de escritorio (X.org, Wayland, miniaturas).
instalar_base_escritorio() {
    echo -e "${GREEN}Instalando entorno de escritorio: $DESKTOP_ENVIRONMENT${NC}"

    # Instalar X.org como base para todos los escritorios
    echo -e "${CYAN}Instalando servidor X.org...${NC}"
    install_pacman_chroot_with_retry "xorg-server"
    install_pacman_chroot_with_retry "xorg-server-common"
    install_pacman_chroot_with_retry "xorg-xinit"
    install_pacman_chroot_with_retry "xorg-xauth"
    install_pacman_chroot_with_retry "xorg-xsetroot"
    install_pacman_chroot_with_retry "xorg-xrandr"
    install_pacman_chroot_with_retry "xorg-setxkbmap"
    install_pacman_chroot_with_retry "xorg-xrdb"
    install_pacman_chroot_with_retry "xorg-apps"
    install_pacman_chroot_with_retry "xterm"
    install_pacman_chroot_with_retry "wayland"            # Protocolo Wayland
    install_pacman_chroot_with_retry "xorg-xwayland"      # Compatibilidad con apps X11
    install_pacman_chroot_with_retry "ffmpegthumbs"
    install_pacman_chroot_with_retry "ffmpegthumbnailer"
    install_pacman_chroot_with_retry "poppler"
    install_pacman_chroot_with_retry "mediainfo"
    install_pacman_chroot_with_retry "freetype2"
    install_pacman_chroot_with_retry "libgsf"
    install_pacman_chroot_with_retry "libnotify"
    install_pacman_chroot_with_retry "tumbler"
    install_pacman_chroot_with_retry "gdk-pixbuf2"
    install_pacman_chroot_with_retry "fontconfig"
    install_pacman_chroot_with_retry "gvfs"
}

# LightDM con el tema slick-greeter y el fondo de Arcris.
# Lo llaman los escritorios que usan LightDM, después de instalar lightdm y
# lightdm-slick-greeter.
configurar_lightdm_slick() {
    sed -i 's/^#greeter-session=example-gtk-gnome$/greeter-session=lightdm-slick-greeter/' /mnt/etc/lightdm/lightdm.conf
    copiar_fondo "backgroundarch.jpge"
    cat > /mnt/etc/lightdm/slick-greeter.conf << 'FINCONF'
[Greeter]
background=/usr/share/pixmaps/backgroundarch.jpge
theme-name=Adwaita-dark
clock-format=%b %e %H:%M
FINCONF
}

# ------------------------------------------------------------------------------------------------
# Gestor de inicio (pantalla de inicio de sesión)
# ------------------------------------------------------------------------------------------------
# DISPLAY_MANAGER (elegido en Extras): auto | sddm | lightdm | atrium | ly | lemurs
#
#   auto   se queda el que instala cada escritorio (GDM en GNOME, SDDM en KDE, Ly en
#          los gestores de ventanas…)
#   otro   se instala el elegido. El del escritorio NO se desinstala: solo se
#          desactiva su servicio y se activa el del elegido.

# Servicios de los gestores de inicio que puede dejar activados un escritorio
GESTORES_INICIO_SERVICIOS="gdm.service sddm.service lightdm.service lxdm.service cosmic-greeter.service ly@tty1.service ly.service lemurs.service atrium.service"

configurar_gestor_inicio() {
    local servicio=""

    case "$DISPLAY_MANAGER" in
        "auto"|"")
            info "Gestor de inicio: el propio del escritorio (automático)"
            return 0
            ;;
    esac

    titulo "Gestor de inicio: $DISPLAY_MANAGER"

    # Sin entorno gráfico solo tienen sentido los gestores de inicio de terminal
    if [ "$INSTALLATION_TYPE" = "TERMINAL" ]; then
        case "$DISPLAY_MANAGER" in
            ly|lemurs) ;;
            *)
                aviso "$DISPLAY_MANAGER necesita un entorno gráfico y la instalación es solo terminal: no se instala"
                return 0
                ;;
        esac
    fi

    case "$DISPLAY_MANAGER" in
        "sddm")
            install_pacman_chroot_with_retry "sddm" || return 1
            servicio="sddm.service"
            ;;
        "lightdm")
            install_pacman_chroot_with_retry "lightdm" || return 1
            install_pacman_chroot_with_retry "lightdm-slick-greeter" || return 1
            configurar_lightdm_slick
            servicio="lightdm.service"
            ;;
        "ly")
            install_pacman_chroot_with_retry "ly" || return 1
            servicio="ly@tty1.service"
            ;;
        "lemurs")
            install_pacman_chroot_with_retry "lemurs" || return 1
            servicio="lemurs.service"
            ;;
        "atrium")
            # Atrium solo está en AUR
            install_yay_chroot_with_retry "atrium" || return 1
            servicio="atrium.service"
            ;;
        *)
            aviso "Gestor de inicio no reconocido '$DISPLAY_MANAGER': se queda el del escritorio"
            return 0
            ;;
    esac

    # Desactivar los demás. No se desinstala ninguno.
    local otro
    for otro in $GESTORES_INICIO_SERVICIOS; do
        [ "$otro" = "$servicio" ] && continue
        if en_chroot "systemctl is-enabled --quiet $otro" 2>/dev/null; then
            info "Desactivando $otro (sigue instalado)"
            en_chroot "systemctl disable $otro" || aviso "No se pudo desactivar $otro"
        fi
    done

    activar_servicio "$servicio"
}
