# ================================================================================================
# escritorios/kde-tokamak.sh — Sesión Tokamak para KDE Plasma (tema oscuro, acento azul)
# ================================================================================================
# Se ejecuta al cargarse. Lo carga escritorios/kde.sh al terminar: es parte de KDE.
# En el instalador no hay ninguna opción «Tokamak»: quien elige KDE se lo encuentra
# al iniciar sesión.
#
# QUÉ ES TOKAMAK
#   Una propuesta de diseño para KDE de Niccolò Venerandi (https://nicco.love/tokamak/):
#   Plasma con un estilo nuevo («Union») y cientos de correcciones propias. No es un
#   escritorio distinto ni una distribución: es una SESIÓN más que se elige al iniciar
#   sesión, al lado de la de Plasma. Es experimental y sale una versión nueva cada día.
#
# CÓMO SE INSTALA AQUÍ
#   1. Ya está instalado el KDE normal de Arcris (escritorios/kde.sh, que es quien carga
#      este archivo). Tokamak se apoya en él y la sesión «Plasma (Wayland)» queda
#      siempre como respaldo.
#   2. Se descarga Tokamak ya compilado: un archivo de unos 570 MB que su autor publica
#      para KDE Linux (tokamak_<versión>.raw), con su suma SHA-256. No hace falta su ISO
#      de 8 GB. El archivo es una imagen EROFS con dos cosas dentro:
#         opt/tokamak/                              el escritorio, autónomo
#         usr/share/wayland-sessions/tokamak.desktop   su entrada en la pantalla de inicio
#   3. Se copian tal cual a /opt/tokamak y a /usr/share/wayland-sessions del sistema
#      instalado. No se toca nada más de /usr.
#   4. Se deja el tema oscuro (Tokamak Dark), el color de acento azul y Tokamak como
#      sesión por defecto.
#   5. Se añade un ajuste para que los vídeos de fondo funcionen en cualquier equipo
#      (config/tokamak/arcris-video.sh).
#
# POR QUÉ FUNCIONA FUERA DE KDE LINUX
#   /opt/tokamak trae dentro su propio Qt, sus KDE Frameworks y su Plasma, y su lanzador
#   (libexec/tokamak-session) los pone por delante de los del sistema solo durante esa
#   sesión. Del sistema usa las bibliotecas generales (gráficos, sonido, fuentes…), y
#   KDE Linux se construye con los paquetes de Arch: por eso encajan.
#
# LO QUE PUEDE FALLAR
#   Cada versión de Tokamak está hecha para los paquetes de Arch de ese día. Se descarga
#   siempre la última, así que al instalar coinciden; pero si meses después Arch cambia
#   una biblioteca de la que Tokamak depende, la sesión Tokamak puede dejar de arrancar.
#   Entonces se entra por «Plasma (Wayland)», que no se ve afectada. Al final de este
#   script se comprueba que a los programas principales no les falte ninguna biblioteca.

titulo "Instalando la sesión Tokamak"

# Dónde anuncia el autor la versión del día, y de dónde se baja si esa página no responde
TOKAMAK_DATOS="https://nicco.love/tokamak/download.json"
TOKAMAK_SERVIDOR="https://pub-839752acc89245aba416d6ab3ea4aa2d.r2.dev"

TOKAMAK_TMP="$(mktemp -d /mnt/var/tmp/arcris-tokamak.XXXXXX)"
TOKAMAK_RAW="$TOKAMAK_TMP/tokamak.raw"
TOKAMAK_MONTAJE="$TOKAMAK_TMP/montaje"
TOKAMAK_VERSION=""
TOKAMAK_SUMA=""

_tokamak_curl() {
    curl -fL --retry 2 --connect-timeout 15 --speed-limit 1000 --speed-time 30 "$@"
}

# download.json dice la versión del día y la dirección de su ISO; el archivo suelto
# está en la misma carpeta que la ISO. Solo se aceptan los valores con la forma esperada.
_tokamak_leer_version() {
    local datos iso
    datos="$(_tokamak_curl -sS "$TOKAMAK_DATOS")" || return 1
    TOKAMAK_VERSION="$(printf '%s' "$datos" | grep -o '"version" *: *"[0-9]\{8,14\}"' | head -n 1 | grep -o '[0-9]\{8,14\}')"
    iso="$(printf '%s' "$datos" | grep -o '"url" *: *"https://[A-Za-z0-9._/-]*\.iso"' | head -n 1 | grep -o 'https://[A-Za-z0-9._/-]*')"
    [ -n "$TOKAMAK_VERSION" ] || return 1
    [ -n "$iso" ] && TOKAMAK_SERVIDOR="${iso%/*}"
    return 0
}

# La suma SHA-256 publicada junto al archivo: 64 dígitos hexadecimales
_tokamak_leer_suma() {
    TOKAMAK_SUMA="$(_tokamak_curl -sS "$TOKAMAK_SERVIDOR/tokamak_$TOKAMAK_VERSION.raw.sha256" | grep -o '^[0-9a-f]\{64\}')"
    [ -n "$TOKAMAK_SUMA" ]
}

# «-C -» continúa una descarga cortada en vez de empezarla de cero
_tokamak_descargar() {
    _tokamak_curl -C - -o "$TOKAMAK_RAW" "$TOKAMAK_SERVIDOR/tokamak_$TOKAMAK_VERSION.raw"
}

_tokamak_suma_correcta() {
    [ -f "$TOKAMAK_RAW" ] && [ "$(sha256sum "$TOKAMAK_RAW" | cut -d' ' -f1)" = "$TOKAMAK_SUMA" ]
}

# La imagen se monta en solo lectura. Si el kernel del LiveCD no pudiera (no tiene
# EROFS), se saca su contenido con fsck.erofs, del paquete erofs-utils.
_tokamak_abrir() {
    mkdir -p "$TOKAMAK_MONTAJE"
    if mount -t erofs -o ro,loop "$TOKAMAK_RAW" "$TOKAMAK_MONTAJE" 2>/dev/null; then
        return 0
    fi
    aviso "No se pudo montar la imagen de Tokamak: se extrae con erofs-utils"
    command -v fsck.erofs >/dev/null 2>&1 || install_pacman_livecd_with_retry "erofs-utils" || return 1
    fsck.erofs --extract="$TOKAMAK_MONTAJE" "$TOKAMAK_RAW" >/dev/null 2>&1
}

_tokamak_cerrar() {
    mountpoint -q "$TOKAMAK_MONTAJE" 2>/dev/null && umount "$TOKAMAK_MONTAJE"
    rm -rf "$TOKAMAK_TMP"
}

# ── 1. Descargar ───────────────────────────────────────────────────────────────
tokamak_instalado=no

if ! _reintentar "consultar la versión de Tokamak" "" _tokamak_leer_version; then
    error "No se pudo saber cuál es la versión actual de Tokamak: no se instala (KDE Plasma queda instalado)"
    _apuntar_fallido "Tokamak (versión)"
elif ! ARCRIS_MAX_INTENTOS=5 _reintentar "suma SHA-256 de Tokamak $TOKAMAK_VERSION" "" _tokamak_leer_suma; then
    error "Tokamak $TOKAMAK_VERSION todavía no está publicado como archivo suelto: no se instala (KDE Plasma queda instalado)"
    _apuntar_fallido "Tokamak $TOKAMAK_VERSION (sin archivo publicado)"
else
    info "Descargando Tokamak $TOKAMAK_VERSION (unos 570 MB)..."
    _reintentar "descarga de Tokamak $TOKAMAK_VERSION" "" _tokamak_descargar

    # ── 2. Comprobar e instalar ────────────────────────────────────────────────
    if ! _tokamak_suma_correcta; then
        error "Tokamak $TOKAMAK_VERSION no se pudo descargar, o el archivo no coincide con su suma SHA-256: no se instala"
        _apuntar_fallido "Tokamak $TOKAMAK_VERSION (descarga o comprobación)"
    elif ! _tokamak_abrir \
         || [ ! -x "$TOKAMAK_MONTAJE/opt/tokamak/libexec/tokamak-session" ] \
         || [ ! -x "$TOKAMAK_MONTAJE/opt/tokamak/bin/startplasma-wayland" ] \
         || [ ! -f "$TOKAMAK_MONTAJE/usr/share/wayland-sessions/tokamak.desktop" ]; then
        error "La imagen de Tokamak $TOKAMAK_VERSION no tiene lo esperado (opt/tokamak y tokamak.desktop): no se instala"
        _apuntar_fallido "Tokamak $TOKAMAK_VERSION (imagen sin el contenido esperado)"
    else
        info "Copiando Tokamak a /opt/tokamak (alrededor de 1 GB)..."
        rm -rf /mnt/opt/tokamak
        mkdir -p /mnt/opt
        if cp -a "$TOKAMAK_MONTAJE/opt/tokamak" /mnt/opt/tokamak \
           && install -Dm644 "$TOKAMAK_MONTAJE/usr/share/wayland-sessions/tokamak.desktop" \
                  /mnt/usr/share/wayland-sessions/tokamak.desktop; then
            chown -R root:root /mnt/opt/tokamak
            echo "$TOKAMAK_VERSION" > /mnt/opt/tokamak/VERSION
            tokamak_instalado=si
        else
            error "No se pudo copiar Tokamak al sistema instalado"
            rm -rf /mnt/opt/tokamak /mnt/usr/share/wayland-sessions/tokamak.desktop
            _apuntar_fallido "Tokamak $TOKAMAK_VERSION (copia)"
        fi
    fi
fi
_tokamak_cerrar

if [ "$tokamak_instalado" = si ]; then
    # ── 3. Tema oscuro y color azul ────────────────────────────────────────────
    # Tokamak guarda sus valores de fábrica en /opt/tokamak/etc/xdg/kdeglobals, que
    # solo se lee dentro de su sesión. Viene con el tema claro; se le cambia el tema
    # global y el esquema de colores por los oscuros. Así el usuario lo encuentra
    # oscuro desde el primer inicio, y la sesión normal de Plasma no cambia.
    TOKAMAK_GLOBALES=/mnt/opt/tokamak/etc/xdg/kdeglobals
    TOKAMAK_TEMAS=/mnt/opt/tokamak/share/plasma/look-and-feel
    if [ -f "$TOKAMAK_GLOBALES" ] && [ -d "$TOKAMAK_TEMAS/org.kde.tokamakdark.desktop" ]; then
        sed -i -e 's/^LookAndFeelPackage=.*/LookAndFeelPackage=org.kde.tokamakdark.desktop/' \
               -e 's/^ColorScheme=.*/ColorScheme=TokamakDark/' "$TOKAMAK_GLOBALES"
        ok "Tokamak: tema oscuro (Tokamak Dark) por defecto"
    else
        aviso "Esta versión de Tokamak no trae el tema oscuro donde se esperaba: queda con el claro"
    fi

    # El color de acento es el de lo seleccionado, las carpetas y los botones
    # activos. Tokamak lo saca del fondo de pantalla (accentColorFromWallpaper),
    # y con su fondo sale morado. Se deja fijo en el azul de Arch, en los valores
    # de fábrica y en sus dos temas globales (claro y oscuro), para que siga azul
    # si el usuario cambia de uno a otro. En Preferencias → Colores se elige otro.
    TOKAMAK_ACENTO="23,147,209"      # rojo,verde,azul → #1793D1
    _tokamak_acento() {
        [ -f "$1" ] || return 0
        sed -i -e '/^AccentColor=/d' -e '/^accentColorFromWallpaper=/d' "$1"
        sed -i "/^ColorScheme=/a accentColorFromWallpaper=false\nAccentColor=$TOKAMAK_ACENTO" "$1"
    }
    _tokamak_acento "$TOKAMAK_GLOBALES"
    _tokamak_acento "$TOKAMAK_TEMAS/org.kde.tokamakdark.desktop/contents/defaults"
    _tokamak_acento "$TOKAMAK_TEMAS/org.kde.tokamak.desktop/contents/defaults"
    if grep -q "^AccentColor=$TOKAMAK_ACENTO" "$TOKAMAK_GLOBALES" 2>/dev/null; then
        ok "Tokamak: color de acento azul"
    else
        aviso "No se pudo fijar el color azul en Tokamak: queda el que saque del fondo de pantalla"
    fi

    # ── 4. Vídeos como fondo de pantalla ───────────────────────────────────────
    # Tokamak deja poner un vídeo de fondo, pero los que vienen en formato AV1 solo
    # se ven si la tarjeta gráfica sabe decodificarlo; en una máquina virtual o con
    # una gráfica de hace unos años el fondo se queda como estaba. config/tokamak/
    # arcris-video.sh lo resuelve al iniciar sesión (ahí está explicado): pregunta a
    # la gráfica con vainfo y, si no sabe AV1, decodifica con el procesador.
    install_pacman_chroot_with_retry "libva-utils"           # vainfo: qué sabe decodificar la gráfica
    if install -Dm644 "$ARCRIS_CONFIG/tokamak/arcris-video.sh" \
           /mnt/opt/tokamak/etc/xdg/plasma-workspace/env/arcris-video.sh; then
        ok "Tokamak: vídeos de fondo también sin decodificación AV1 en la gráfica"
    else
        aviso "No se pudo copiar el ajuste de vídeo de Tokamak: los vídeos AV1 pueden no verse como fondo"
    fi

    # ── 5. Sesión por defecto ──────────────────────────────────────────────────
    # SDDM abre la última sesión usada, que apunta en este archivo. En un sistema
    # recién instalado no existe: se le deja apuntada Tokamak. En la pantalla de
    # inicio se puede cambiar a «Plasma (Wayland)» cuando se quiera.
    mkdir -p /mnt/var/lib/sddm
    printf '[Last]\nSession=/usr/share/wayland-sessions/tokamak.desktop\nUser=%s\n' "$USER" > /mnt/var/lib/sddm/state.conf
    en_chroot "chown -R sddm:sddm /var/lib/sddm" 2>/dev/null || true

    # ── 6. ¿Le falta alguna biblioteca? ────────────────────────────────────────
    # Se pregunta a cada programa principal qué bibliotecas no encuentra, con las
    # de /opt/tokamak por delante, que es como se ejecutan en la sesión.
    tokamak_faltan="$(en_chroot 'for programa in kwin_wayland plasmashell startplasma-wayland ksmserver; do
            [ -x /opt/tokamak/bin/$programa ] || continue
            LD_LIBRARY_PATH=/opt/tokamak/lib ldd /opt/tokamak/bin/$programa 2>/dev/null | grep "not found"
        done | sort -u' 2>/dev/null)"
    if [ -n "$tokamak_faltan" ]; then
        aviso "A Tokamak $TOKAMAK_VERSION le faltan bibliotecas en este sistema; puede que su sesión no arranque:"
        echo "$tokamak_faltan"
        info "Si no arranca, elige «Plasma (Wayland)» en la pantalla de inicio."
        _apuntar_fallido "Tokamak $TOKAMAK_VERSION (bibliotecas que faltan)"
    else
        ok "Tokamak $TOKAMAK_VERSION instalado: sesión «Tokamak» en la pantalla de inicio"
    fi
fi
