# ================================================================================================
# escritorios/kde.sh — Entorno de escritorio: KDE Plasma
# ================================================================================================
# Se ejecuta al cargarse (lo carga pasos/07-escritorio.sh cuando DESKTOP_ENVIRONMENT="KDE").
#
# Instala KDE Plasma y, al final, le añade la sesión Tokamak en tema oscuro, que queda
# como la sesión por defecto (escritorios/kde-tokamak.sh). Si Tokamak no se puede
# descargar, queda el KDE Plasma normal, completo.
#
# Lista «funcional»: el escritorio completo más las aplicaciones de uso diario.
# Solo se piden los paquetes que hacen falta; lo demás llega como dependencia:
#
#   plasma-desktop  trae plasma-workspace, kwin (con XWayland), systemsettings,
#                   powerdevil, polkit-kde-agent, kscreenlocker, krunner, breeze,
#                   plasma-integration, xdg-user-dirs y PipeWire
#   dolphin         trae kio-extras (se pide igual: de él dependen las miniaturas,
#                   los móviles por MTP y las carpetas de red)
#
# Plasma 6.8 solo tiene sesión Wayland: por eso ya no se pide xorg-server. Los
# programas que aún son de X11 funcionan con XWayland, que llega con kwin.
#
# Respecto a la lista anterior:
#   fuera    kvantum y qt6-wayland (no hacen falta en un KDE normal), plasma-firewall
#            (solo es la pantalla de ajustes: sin ufw o firewalld no hace nada) y
#            flatpak (lo instala pasos/08-apps.sh si se activa en Extras)
#   nuevos   kwallet-pam (abre la cartera al iniciar sesión: sin él KDE pide su
#            contraseña cada vez para conectar al Wi-Fi) y plasma-disks
#            y ocho paquetes pequeños de funciones opcionales (ver el último bloque)

echo -e "${CYAN}Instalando KDE Plasma Desktop...${NC}"

# ── Escritorio ─────────────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "plasma-desktop"            # Escritorio Plasma (Wayland)
install_pacman_chroot_with_retry "plasma-nm"                 # Red (NetworkManager)
install_pacman_chroot_with_retry "plasma-pa"                 # Volumen y dispositivos de sonido
install_pacman_chroot_with_retry "kscreen"                   # Pantallas: resolución, escala, monitores
install_pacman_chroot_with_retry "bluedevil"                 # Bluetooth
install_pacman_chroot_with_retry "xdg-desktop-portal-kde"    # Diálogos de archivos, capturas y compartir pantalla
install_pacman_chroot_with_retry "kwallet-pam"               # Abre la cartera de contraseñas al iniciar sesión

# ── Apariencia ─────────────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "breeze-gtk"                # Tema Breeze para programas GTK
install_pacman_chroot_with_retry "kde-gtk-config"            # Aplica el tema de KDE a los programas GTK
install_pacman_chroot_with_retry "kdeplasma-addons"          # Widgets adicionales

# ── Gestor de inicio ───────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "sddm"                      # Pantalla de inicio de sesión
install_pacman_chroot_with_retry "sddm-kcm"                  # Configurarla desde Preferencias

# ── Aplicaciones ───────────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "konsole"                   # Terminal
install_pacman_chroot_with_retry "dolphin"                   # Gestor de archivos
install_pacman_chroot_with_retry "kio-extras"                # Miniaturas, móviles (MTP) y carpetas de red en Dolphin
install_pacman_chroot_with_retry "kate"                      # Editor de texto
install_pacman_chroot_with_retry "ark"                       # Compresor
install_pacman_chroot_with_retry "spectacle"                 # Capturas de pantalla
install_pacman_chroot_with_retry "gwenview"                  # Visor de imágenes
install_pacman_chroot_with_retry "okular"                    # Visor de PDF
install_pacman_chroot_with_retry "kcalc"                     # Calculadora
install_pacman_chroot_with_retry "kdeconnect"                # Integración con el móvil
install_pacman_chroot_with_retry "plasma-browser-integration"  # Integración con el navegador

# ── Miniaturas y formatos de imagen ────────────────────────────────────────────
install_pacman_chroot_with_retry "kdegraphics-thumbnailers"  # Miniaturas de PDF y fotos RAW
install_pacman_chroot_with_retry "ffmpegthumbs"              # Miniaturas de vídeo
install_pacman_chroot_with_retry "kimageformats"             # Más formatos de imagen
install_pacman_chroot_with_retry "qt6-imageformats"          # Más formatos de imagen (Qt)
install_pacman_chroot_with_retry "qt5-wayland"               # Programas antiguos (Qt5) en Wayland

# ── Sistema ────────────────────────────────────────────────────────────────────
install_pacman_chroot_with_retry "kinfocenter"               # Información del sistema
install_pacman_chroot_with_retry "plasma-systemmonitor"      # Monitor del sistema
install_pacman_chroot_with_retry "plasma-disks"              # Avisa si un disco empieza a fallar (SMART)
install_pacman_chroot_with_retry "partitionmanager"          # Gestor de particiones
install_pacman_chroot_with_retry "kwalletmanager"            # Ver y editar la cartera de contraseñas
install_pacman_chroot_with_retry "discover"                  # Centro de software (con Flatpak, si se activó en Extras)

# ── Funciones que solo aparecen si está el paquete ─────────────────────────────
# Sin ellos KDE arranca igual, pero el botón o la opción correspondiente no hace
# nada. Los servicios de power-profiles-daemon, rtkit y fwupd no se activan aquí:
# el sistema los arranca solo cuando un programa los pide (D-Bus).
install_pacman_chroot_with_retry "libatomic"                 # «Abrir como administrador» en Dolphin
install_pacman_chroot_with_retry "kdoctools"                 # Botón «Ayuda» y manuales de KDE
install_pacman_chroot_with_retry "power-profiles-daemon"     # Perfil de energía: ahorro, equilibrado, rendimiento
install_pacman_chroot_with_retry "fwupd"                     # Actualizaciones de firmware en Discover
install_pacman_chroot_with_retry "openconnect"               # VPN tipo Cisco AnyConnect en el menú de red (*)
install_pacman_chroot_with_retry "libappimage"               # Miniaturas de archivos AppImage
install_pacman_chroot_with_retry "qt6-networkauth"           # Cuentas en línea (Mastodon)
install_pacman_chroot_with_retry "rtkit"                     # Prioridad en tiempo real para el sonido (PipeWire)
# (*) Con openconnect aparece la opción; para conectar de verdad hace falta además
#     networkmanager-openconnect, que no se instala porque arrastra WebKitGTK (≈100 MB).
# No se instala libkgapi (cuentas de Google): la sesión Tokamak pide una versión más
# nueva que la de los repositorios de Arch y no la usaría.

chroot /mnt /bin/bash -c "systemctl enable sddm" || echo -e "${RED}ERROR: Falló systemctl enable${NC}"

# ── Sesión Tokamak ─────────────────────────────────────────────────────────────
# shellcheck disable=SC1091
source "$ARCRIS_DIR/escritorios/kde-tokamak.sh"
