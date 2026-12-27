# ================================================================================================
# Paso 7 — Entorno gráfico: escritorio o gestor de ventanas, y gestor de inicio
# ================================================================================================
# Se ejecuta al cargarse.
#
#   INSTALLATION_TYPE     TERMINAL | DESKTOP | WINDOW_MANAGER
#   DESKTOP_ENVIRONMENT   GNOME | KDE | XFCE4 | BUDGIE | CINNAMON | LXDE | LXQT | COSMIC | MATE |
#                         CUTEFISH | UKUI | PANTHEON | ENLIGHTENMENT       → escritorios/<nombre>.sh
#   WINDOW_MANAGER        HYPRLAND | MIST | NIRI | SWAY | MANGO | DWL | DWM | I3WM | BSPWM | QTITLE |
#                         AWESOME | XMONAD | OPENBOX                       → escritorios/wm/<nombre>.sh
#   DISPLAY_MANAGER       auto | sddm | lightdm | atrium | ly | lemurs     (ver escritorios/comun.sh)

# ── Home del usuario ───────────────────────────────────────────────────────────
titulo "Copiando archivos de configuración de bashrc"

cp "$ARCRIS_DATOS/bashrc" "/mnt/home/$USER/.bashrc"
cp "$ARCRIS_DATOS/bashrc-root" /mnt/root/.bashrc
propietario_usuario ".bashrc"

# Carpetas del usuario (Documentos, Descargas…)
en_chroot "su - $USER -c 'xdg-user-dirs-update'" || aviso "No se pudieron crear las carpetas del usuario"

update_system_chroot

cp "$ARCRIS_DATOS/pacman-chroot.conf" /mnt/etc/pacman.conf
copiar_fondo

mkdir -p "/mnt/home/$USER/.config/fastfetch"
en_chroot "cp /usr/share/fastfetch/presets/screenfetch.jsonc /home/$USER/.config/fastfetch/config.jsonc" \
    || error "No se copió la configuración de fastfetch"
propietario_usuario ".config"

# ── Entorno gráfico ────────────────────────────────────────────────────────────
titulo "Configurando entorno gráfico: $INSTALLATION_TYPE"

# shellcheck disable=SC1091
source "$ARCRIS_DIR/escritorios/comun.sh"

case "$INSTALLATION_TYPE" in
    "TERMINAL")
        info "Instalación solo terminal - No se instalará entorno gráfico"
        ;;

    "DESKTOP")
        ESCRITORIO_ARCHIVO=""
        case "$DESKTOP_ENVIRONMENT" in
            "GNOME")         ESCRITORIO_ARCHIVO="gnome" ;;
            "BUDGIE")        ESCRITORIO_ARCHIVO="budgie" ;;
            "CINNAMON")      ESCRITORIO_ARCHIVO="cinnamon" ;;
            "COSMIC")        ESCRITORIO_ARCHIVO="cosmic" ;;
            "CUTEFISH")      ESCRITORIO_ARCHIVO="cutefish" ;;
            "UKUI")          ESCRITORIO_ARCHIVO="ukui" ;;
            "PANTHEON")      ESCRITORIO_ARCHIVO="pantheon" ;;
            "ENLIGHTENMENT") ESCRITORIO_ARCHIVO="enlightenment" ;;
            "KDE")           ESCRITORIO_ARCHIVO="kde" ;;
            "LXDE")          ESCRITORIO_ARCHIVO="lxde" ;;
            "LXQT")          ESCRITORIO_ARCHIVO="lxqt" ;;
            "MATE")          ESCRITORIO_ARCHIVO="mate" ;;
            "XFCE4")         ESCRITORIO_ARCHIVO="xfce4" ;;
        esac

        echo -e "${GREEN}Instalando entorno de escritorio: $DESKTOP_ENVIRONMENT${NC}"
        instalar_base_escritorio

        if [ -n "$ESCRITORIO_ARCHIVO" ]; then
            # shellcheck disable=SC1090
            source "$ARCRIS_DIR/escritorios/$ESCRITORIO_ARCHIVO.sh"
        else
            aviso "Entorno de escritorio no reconocido: $DESKTOP_ENVIRONMENT"
        fi
        ;;

    "WINDOW_MANAGER")
        WM_ARCHIVO=""
        case "$WINDOW_MANAGER" in
            "I3WM"|"I3")       WM_ARCHIVO="i3" ;;
            "AWESOME")         WM_ARCHIVO="awesome" ;;
            "BSPWM")           WM_ARCHIVO="bspwm" ;;
            "DWM")             WM_ARCHIVO="dwm" ;;
            "DWL")             WM_ARCHIVO="dwl" ;;
            "HYPRLAND")        WM_ARCHIVO="hyprland" ;;
            "MIST")            WM_ARCHIVO="mist" ;;
            "MANGO")           WM_ARCHIVO="mango" ;;
            "NIRI")            WM_ARCHIVO="niri" ;;
            "OPENBOX")         WM_ARCHIVO="openbox" ;;
            "QTITLE"|"QTILE")  WM_ARCHIVO="qtile" ;;
            "SWAY")            WM_ARCHIVO="sway" ;;
            "XMONAD")          WM_ARCHIVO="xmonad" ;;
            *)
                aviso "Gestor de ventanas no reconocido: $WINDOW_MANAGER"
                info "Instalando i3 como alternativa..."
                WINDOW_MANAGER="I3WM"
                WM_ARCHIVO="i3"
                ;;
        esac

        # shellcheck disable=SC1091
        source "$ARCRIS_DIR/escritorios/wm/comun.sh"

        echo -e "${GREEN}Instalando gestor de ventanas: $WINDOW_MANAGER${NC}"
        instalar_base_wm

        # shellcheck disable=SC1090
        source "$ARCRIS_DIR/escritorios/wm/$WM_ARCHIVO.sh"

        configurar_kitty
        crear_sesion_wm
        propietario_usuario ".config"
        ;;

    *)
        aviso "Tipo de instalación no reconocido '$INSTALLATION_TYPE': no se instala entorno gráfico"
        ;;
esac

# ── Gestor de inicio elegido en Extras ─────────────────────────────────────────
configurar_gestor_inicio || aviso "No se pudo instalar el gestor de inicio $DISPLAY_MANAGER: se queda el del escritorio"
pausa
