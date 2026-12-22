# ================================================================================================
# escritorios/kde.sh — Entorno de escritorio: KDE Plasma
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="KDE").
# La lista de paquetes es la misma que tenía entorno_grafico.sh.

echo -e "${CYAN}Instalando KDE Plasma Desktop...${NC}"
# Base Xorg/Wayland
install_pacman_chroot_with_retry "xorg-server"           # Para sesión X11
install_pacman_chroot_with_retry "wayland"               # Para sesión Wayland

# Plasma Core Mínimo
install_pacman_chroot_with_retry "plasma-desktop"   # Escritorio base
install_pacman_chroot_with_retry "plasma-workspace" # Workspace esencial
install_pacman_chroot_with_retry "kwin"            # Compositor (Wayland + X11)

# Configuración y sistema
install_pacman_chroot_with_retry "systemsettings"        # Configuración del sistema
install_pacman_chroot_with_retry "kinfocenter"          # Información del sistema
install_pacman_chroot_with_retry "kscreen"              # Gestión de pantallas

# Display Manager
install_pacman_chroot_with_retry "sddm"                  # Display Manager
install_pacman_chroot_with_retry "sddm-kcm"             # Configurar SDDM desde Plasma

# Hardware y Red (Esencial)
install_pacman_chroot_with_retry "plasma-nm"       # NetworkManager
install_pacman_chroot_with_retry "powerdevil"      # Gestión de energía
install_pacman_chroot_with_retry "plasma-pa"       # Control de audio
install_pacman_chroot_with_retry "bluedevil"        # Bluetooth

# Autenticación y seguridad
install_pacman_chroot_with_retry "polkit-kde-agent"      # Autenticación
install_pacman_chroot_with_retry "kwallet"               # Gestor de contraseñas
install_pacman_chroot_with_retry "kwalletmanager"        # GUI para kwallet
install_pacman_chroot_with_retry "kvantum"                # SVG-based theme engine for Qt6
install_pacman_chroot_with_retry "qt5-wayland"
install_pacman_chroot_with_retry "qt6-wayland"
# kwin-effects-glass-git

# Portales XDG
install_pacman_chroot_with_retry "xdg-desktop-portal-kde"  # Portal KDE
install_pacman_chroot_with_retry "xdg-desktop-portal"    # Base de portales

# Tema y apariencia
install_pacman_chroot_with_retry "breeze"                # Tema Plasma
install_pacman_chroot_with_retry "breeze-gtk"            # Tema GTK
install_pacman_chroot_with_retry "kde-gtk-config"        # Configurar apps GTK
install_pacman_chroot_with_retry "kdeplasma-addons"      # Widgets adicionales

# Aplicaciones KDE básicas
install_pacman_chroot_with_retry "konsole"               # Terminal
install_pacman_chroot_with_retry "dolphin"               # Gestor de archivos
install_pacman_chroot_with_retry "kate"                  # Editor de texto
install_pacman_chroot_with_retry "spectacle"             # Capturas de pantalla
install_pacman_chroot_with_retry "ark"                   # Compresor
install_pacman_chroot_with_retry "kcalc"                 # Calculadora
install_pacman_chroot_with_retry "gwenview"              # Visor de imágenes
install_pacman_chroot_with_retry "okular"                # Visor de PDFs
install_pacman_chroot_with_retry "kdeconnect"            # Integración con móvil

# Sistema de archivos y multimedia
install_pacman_chroot_with_retry "kdegraphics-thumbnailers"  # Miniaturas
install_pacman_chroot_with_retry "ffmpegthumbs"          # Miniaturas de video
install_pacman_chroot_with_retry "kimageformats"         # Formatos de imagen adicionales
install_pacman_chroot_with_retry "qt6-imageformats"      # Más formatos de imagen

# Herramientas del sistema
install_pacman_chroot_with_retry "plasma-systemmonitor"  # Monitor de sistema
install_pacman_chroot_with_retry "partitionmanager"      # Gestor de particiones

# Gestor de software
install_pacman_chroot_with_retry "discover"              # Centro de software
install_pacman_chroot_with_retry "flatpak"               # Soporte Flatpak

# Extras útiles
install_pacman_chroot_with_retry "plasma-browser-integration"  # Integración con navegadores
install_pacman_chroot_with_retry "plasma-firewall"       # Configurar firewall

chroot /mnt /bin/bash -c "systemctl enable sddm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"
