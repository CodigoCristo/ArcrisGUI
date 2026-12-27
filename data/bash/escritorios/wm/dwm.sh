# ================================================================================================
# escritorios/wm/dwm.sh — Gestor de ventanas: DWM (X.org)
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando WINDOW_MANAGER="DWM").
#
# dwm y sus compañeros (st, slock, slstatus) se configuran editando su config.h
# y recompilando. El instalador lleva dentro la configuración ya hecha
# (config/dwm/dwm.zip, sacada de https://github.com/CodigoCristo/dotfiles_dwm),
# así que no hace falta internet para dejarla puesta:
#
#   .config/dwm/        dwm 6.8 con sus parches, autostart.sh y screen.sh
#   .config/st/         terminal
#   .config/slock/      bloqueo de pantalla
#   .config/slstatus/   texto de la barra
#   .config/rofi/  .config/gtk-3.0/  .config/fastfetch/
#
# Un programa para cada cosa: st de terminal (también la flotante de Mod+`),
# rustyfiles de explorador, rofi de lanzador y ARandR para la pantalla. Por eso
# no se instalan xterm, alacritty, kitty, thunar ni pcmanfm.
#
# Los paquetes dwm y st de AUR se instalan igualmente: si la compilación de la
# plantilla fallara, la sesión arrancaría con ellos. Lo compilado va a
# /usr/local/bin, que tiene preferencia sobre /usr/bin.

DWM_CONFIG="/home/$USER/.config"

echo -e "${CYAN}Instalando Extras Window Manager...${NC}"
install_pacman_chroot_with_retry "xorg-server" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xinit" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xauth" #necesarios para correr el entorno gráfico Xorg.
install_pacman_chroot_with_retry "xorg-xrandr" #Configurar pantallas en tiempo real en el entorno gráfico Xorg.
install_pacman_chroot_with_retry "network-manager-applet" #Para gestionar conexiones de red desde la bandeja del sistema.
install_pacman_chroot_with_retry "rofi" #Lanzadores de aplicaciones. Rofi es más moderno y configurable.
install_pacman_chroot_with_retry "feh"                # Alternativa a nitrogen
install_pacman_chroot_with_retry "pavucontrol" #Control de volumen gráfico para PulseAudio/PipeWire.
install_pacman_chroot_with_retry "dunst" #Notificaciones en pantalla.
install_pacman_chroot_with_retry "lxappearance" #Para configurar temas GTK.
install_pacman_chroot_with_retry "xss-lock"           # Activador de bloqueo automático
install_pacman_chroot_with_retry "slock"              # Bloqueador de pantalla
install_pacman_chroot_with_retry "maim" #Captura de pantalla.
install_pacman_chroot_with_retry "xclip" #Copiar y pegar texto entre aplicaciones.
install_pacman_chroot_with_retry "arandr" #Configuración de monitores: resolución, posición y giro de cada pantalla.
install_pacman_chroot_with_retry "polkit-gnome" #Para gestionar contraseñas de administración.
install_pacman_chroot_with_retry "unclutter" #Oculta el cursor tras inactividad.

# ── Lo que usa la configuración de la plantilla ────────────────────────────────
install_pacman_chroot_with_retry "xorg-xsetroot"      # autostart_blocking.sh: cursor del fondo
install_pacman_chroot_with_retry "xorg-xrdb"          # autostart_blocking.sh: ~/.Xresources
install_pacman_chroot_with_retry "xorg-xset"
install_pacman_chroot_with_retry "xorg-xkill"         # Mod+X: cerrar una ventana colgada
install_pacman_chroot_with_retry "xdotool"            # captura de la ventana activa
install_pacman_chroot_with_retry "xsel"
install_pacman_chroot_with_retry "dmenu"
install_pacman_chroot_with_retry "brightnessctl"      # teclas de brillo
install_pacman_chroot_with_retry "libpulse"           # pactl: teclas de volumen
install_pacman_chroot_with_retry "pamixer"
install_pacman_chroot_with_retry "alsa-utils"
install_pacman_chroot_with_retry "alsa-plugins"
install_pacman_chroot_with_retry "inotify-tools"
install_pacman_chroot_with_retry "lsb-release"
install_pacman_chroot_with_retry "wget"
install_pacman_chroot_with_retry "xdg-user-dirs"
install_pacman_chroot_with_retry "adw-gtk-theme"      # tema GTK (adw-gtk3-dark)
install_pacman_chroot_with_retry "cosmic-icon-theme"  # iconos (Cosmic)
install_pacman_chroot_with_retry "lxde-icon-theme"
install_pacman_chroot_with_retry "ttf-jetbrains-mono-nerd"   # fuente de la barra
install_pacman_chroot_with_retry "ttf-liberation-mono-nerd"
install_pacman_chroot_with_retry "ttf-nerd-fonts-symbols"    # iconos de slstatus
install_pacman_chroot_with_retry "noto-fonts"
install_pacman_chroot_with_retry "gnu-free-fonts"

# ── Para compilar dwm, st, slock y slstatus ────────────────────────────────────
install_pacman_chroot_with_retry "libx11"
install_pacman_chroot_with_retry "libxft"
install_pacman_chroot_with_retry "libxinerama"
install_pacman_chroot_with_retry "libxext"
install_pacman_chroot_with_retry "libxrandr"
install_pacman_chroot_with_retry "freetype2"
install_pacman_chroot_with_retry "fontconfig"
install_pacman_chroot_with_retry "imlib2"             # slock: imagen de fondo
install_pacman_chroot_with_retry "alsa-lib"           # slstatus: volumen
install_pacman_chroot_with_retry "pkgconf"

echo -e "${CYAN}Instalando DWM Window Manager...${NC}"
install_yay_chroot_with_retry "dwm"
install_yay_chroot_with_retry "st"
install_yay_chroot_with_retry "slock"
install_yay_chroot_with_retry "ttf-noto-emoji-monochrome"

# Explorador de archivos: rustyfiles, en tema oscuro. Si no se puede instalar,
# se instala pcmanfm, que es el que trae la plantilla en Mod+E.
instalar_explorador_rustyfiles

# La pantalla se ajusta sola en las máquinas virtuales (lo lanzan screen.sh y
# autostart.sh de la plantilla)
instalar_pantalla_auto

# ── Plantilla ──────────────────────────────────────────────────────────────────
echo -e "${CYAN}Copiando la configuración de DWM...${NC}"
if ! unzip -o -q "$ARCRIS_CONFIG/dwm/dwm.zip" -d "/mnt/home/$USER/"; then
    error "No se pudo descomprimir la configuración de DWM"
    _apuntar_fallido "configuración de DWM (dwm.zip)"
fi

# Mod+E abre rustyfiles cuando quedó instalado
if [ -x /mnt/usr/bin/rustyfiles ] && [ -f "/mnt$DWM_CONFIG/dwm/config.h" ]; then
    sed -i 's/{ "pcmanfm", NULL }/{ "rustyfiles", NULL }/' "/mnt$DWM_CONFIG/dwm/config.h"
fi

propietario_usuario ".config"

# ── Compilar e instalar ────────────────────────────────────────────────────────
# Se compila como el usuario (los archivos quedan suyos y puede recompilar) y
# se instala como root en /usr/local/bin.
for herramienta in dwm st slock slstatus; do
    echo -e "${CYAN}Compilando $herramienta...${NC}"
    if en_chroot "cd $DWM_CONFIG/$herramienta && sudo -u $USER make clean && sudo -u $USER make && make install"; then
        ok "$herramienta compilado e instalado"
    elif [ "$herramienta" = "slstatus" ]; then
        aviso "No se pudo compilar slstatus: la barra no mostrará el estado del sistema"
    else
        aviso "No se pudo compilar $herramienta: se usará el del paquete, sin la configuración de la plantilla"
    fi
done

copiar_fondo

if [ -x /mnt/usr/local/bin/dwm ]; then
    echo -e "${GREEN}DWM instalado correctamente!${NC}"
fi
