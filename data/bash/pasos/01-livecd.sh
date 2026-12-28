# ================================================================================================
# Paso 1 — Preparar el LiveCD: hora, teclado, llaves de pacman y mirrors
# ================================================================================================
# Se ejecuta al cargarse (lo llama install.sh con ejecutar_paso). No toca el disco.

titulo "Configurando LiveCD"

# Zona horaria y reloj
timedatectl set-timezone "$TIMEZONE" || aviso "No se pudo poner la zona horaria $TIMEZONE en el LiveCD"
hwclock -w 2>/dev/null || true
hwclock --systohc --rtc=/dev/rtc0 2>/dev/null || true

# Idioma elegido, disponible también en el LiveCD (se añade, no se sustituye lo que hay).
# LOCALE ya trae el ".UTF-8" (por ejemplo es_PE.UTF-8).
if ! grep -qxF "$LOCALE UTF-8" /etc/locale.gen 2>/dev/null; then
    echo "$LOCALE UTF-8" >> /etc/locale.gen
    locale-gen || aviso "locale-gen falló en el LiveCD"
fi

timedatectl status || true
echo ""
date +' %A, %B %d, %Y - %r'

# Teclado en el LiveCD
info "Aplicando el teclado elegido al LiveCD..."
localectl set-keymap "$KEYMAP_TTY" 2>/dev/null || true
localectl set-x11-keymap "$KEYBOARD_LAYOUT" pc105 "" "" 2>/dev/null || true

# Llaves de pacman
titulo "Actualizando lista de Keys en LiveCD"
update_repositories
install_pacman_livecd_with_retry "archlinux-keyring"
chmod 700 /root/.gnupg 2>/dev/null || true
chmod 600 /root/.gnupg/* 2>/dev/null || true
run_command_with_retry "pacman-key --init"
run_command_with_retry "pacman-key --populate archlinux"

# Herramientas que usa el instalador
install_pacman_livecd_with_retry "reflector"
install_pacman_livecd_with_retry "python"
install_pacman_livecd_with_retry "rsync"

# Mirrors más rápidos
titulo "Actualizando mejores listas de Mirrors"
# Hasta 3 intentos (no los 30 de una descarga de paquetes): si reflector no
# puede, la instalación sigue igual con los mirrors que ya trae el LiveCD.
if ARCRIS_MAX_INTENTOS=3 _reintentar "elegir los mirrors más rápidos (reflector)" "" \
        reflector --verbose --latest 6 --protocol https --sort rate --save /etc/pacman.d/mirrorlist; then
    ok "Mirrors actualizados"
else
    aviso "reflector falló: se sigue con la lista de mirrors que ya tenía el LiveCD"
fi
cat /etc/pacman.d/mirrorlist
pausa
