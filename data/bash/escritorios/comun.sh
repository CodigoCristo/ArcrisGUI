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
# Lo llaman los escritorios que traen LightDM de serie (XFCE, Cinnamon, MATE,
# Budgie, UKUI), después de instalar lightdm y lightdm-slick-greeter. También es
# la reserva si el tema reactive no se puede poner.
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

# LightDM con el greeter web (lightdm-webkit2-greeter) y el tema «reactive». Es
# lo que se pone cuando LightDM se elige en Extras.
#
# El tema viene con el instalador, ya preparado, en config/lightdm/reactive (ver
# tools/lightdm-tema/generar.py): con su fondo original (el muro), en modo
# oscuro y con el logo de Arch como icono de usuario. Aquí solo se instala el
# greeter, se copia la carpeta y se activa.
#
# Devuelve 1 si no se pudo dejar listo, sin haber tocado lightdm.conf: quien
# llama configura entonces slick-greeter, para que LightDM no se quede sin
# pantalla de inicio.
configurar_lightdm_reactive() {
    local origen="$ARCRIS_CONFIG/lightdm/reactive"
    local destino="/mnt/usr/share/lightdm-webkit/themes/reactive"
    local greeter_conf="/mnt/etc/lightdm/lightdm-webkit2-greeter.conf"
    local lightdm_conf="/mnt/etc/lightdm/lightdm.conf"

    if [ ! -f "$origen/index.html" ]; then
        aviso "No se encontró el tema de LightDM en $origen"
        return 1
    fi

    install_pacman_chroot_with_retry "lightdm-webkit2-greeter" || return 1
    if [ ! -f "$greeter_conf" ] || [ ! -f "$lightdm_conf" ]; then
        aviso "Falta la configuración de LightDM o de su greeter web"
        return 1
    fi

    # El tema
    rm -rf "$destino"
    mkdir -p "$(dirname "$destino")"
    if ! cp -r "$origen" "$destino"; then
        rm -rf "$destino"
        aviso "No se pudo copiar el tema de LightDM"
        return 1
    fi
    chmod -R a+rX "$destino"

    # Que el greeter use ese tema
    sed -i 's/^webkit_theme[[:space:]]*=.*/webkit_theme        = reactive/' "$greeter_conf"
    if ! grep -q '^webkit_theme[[:space:]]*= reactive$' "$greeter_conf"; then
        aviso "No se pudo activar el tema en lightdm-webkit2-greeter.conf"
        return 1
    fi

    # El fondo de Arcris no es el del tema (usa el suyo, el muro), pero se deja
    # en la carpeta donde el tema busca los fondos que permite elegir desde sus
    # ajustes. Si falta, no pasa nada.
    if [ -f "$ARCRIS_FONDO" ]; then
        mkdir -p /mnt/usr/share/backgrounds
        cp "$ARCRIS_FONDO" /mnt/usr/share/backgrounds/backgroundarch.jpg 2>/dev/null || true
    fi

    # Y, lo último, que LightDM arranque con el greeter web (sea cual sea el que
    # tuviera puesto: el de ejemplo, comentado, o el de un escritorio)
    sed -i 's/^#\?greeter-session=.*/greeter-session=lightdm-webkit2-greeter/' "$lightdm_conf"
    if ! grep -q '^greeter-session=lightdm-webkit2-greeter$' "$lightdm_conf"; then
        aviso "No se pudo activar el greeter web en lightdm.conf"
        return 1
    fi

    ok "LightDM con el tema reactive"
}

# SDDM con el tema «Silent» (preajuste nord) y el logo de Arch como icono de
# usuario. Es lo que se pone cuando SDDM se elige en Extras.
#
# El tema viene con el instalador, ya preparado, en config/sddm/silent (ver
# tools/sddm-tema/generar.py). Aquí se instala lo que necesita para cargar, se
# copian la carpeta y su letra, y se activa con un archivo propio en
# /etc/sddm.conf.d: no se toca ningún archivo de configuración que ya exista.
#
# Devuelve 1 si no se pudo dejar listo, sin haberlo activado: SDDM se queda
# entonces con su tema de serie, que funciona igual.
configurar_sddm_silent() {
    local origen="$ARCRIS_CONFIG/sddm/silent"
    local destino="/mnt/usr/share/sddm/themes/silent"
    local letras="/mnt/usr/share/fonts/sddm-silent"
    local conf="/mnt/etc/sddm.conf.d/10-arcris-tema.conf"
    local paquete

    if [ ! -f "$origen/Main.qml" ]; then
        aviso "No se encontró el tema de SDDM en $origen"
        return 1
    fi

    # Lo que el tema necesita para cargar. Si faltara algo, SDDM mostraría una
    # pantalla de error en lugar del tema: por eso sin ello no se activa.
    for paquete in qt6-svg qt6-virtualkeyboard qt6-multimedia-ffmpeg qt6-imageformats; do
        install_pacman_chroot_with_retry "$paquete" || return 1
    done

    # El tema
    rm -rf "$destino"
    mkdir -p "$(dirname "$destino")"
    if ! cp -r "$origen" "$destino"; then
        rm -rf "$destino"
        aviso "No se pudo copiar el tema de SDDM"
        return 1
    fi
    chmod -R a+rX "$destino"

    # Su letra (Red Hat Display), donde la encuentra todo el sistema. En carpeta
    # propia, para no chocar con un paquete de esa letra que se instale después.
    rm -rf "$letras"
    mkdir -p "$letras"
    if cp "$destino"/fonts/redhat/*.otf "$destino/fonts/OFL.txt" "$letras/" 2>/dev/null; then
        chmod -R a+rX "$letras"
        en_chroot "fc-cache -f /usr/share/fonts/sddm-silent" >/dev/null 2>&1 || true
    else
        rm -rf "$letras"
        aviso "No se pudo copiar la letra del tema de SDDM: usará la del sistema"
    fi

    # Y, lo último, activarlo. El teclado en pantalla del tema necesita las dos
    # líneas de [General].
    mkdir -p "$(dirname "$conf")"
    cat > "$conf" << 'FINCONF'
# Puesto por el instalador Arcris: tema «Silent» para SDDM.
# Para volver al tema de serie de SDDM basta con borrar este archivo.
[Theme]
Current=silent

[General]
InputMethod=qtvirtualkeyboard
GreeterEnvironment=QML2_IMPORT_PATH=/usr/share/sddm/themes/silent/components/,QT_IM_MODULE=qtvirtualkeyboard
FINCONF
    if ! grep -qx 'Current=silent' "$conf" 2>/dev/null; then
        rm -f "$conf"
        aviso "No se pudo activar el tema de SDDM en /etc/sddm.conf.d"
        return 1
    fi

    ok "SDDM con el tema Silent (nord)"
}

# Atrium con un tema oscuro propio y backgroundarch.jpg de fondo. Es lo que se
# pone cuando Atrium se elige en Extras.
#
# El tema es un archivo CSS que viene con el instalador
# (config/atrium/arcris-oscuro.css). Atrium lee de /etc/atrium-greeter.conf qué
# tema y qué fondo usar: aquí se copian los dos archivos y se añaden esas dos
# líneas al final. El resto de ese archivo no se toca.
#
# Devuelve 1 si no se pudo, sin haber cambiado la configuración: Atrium se
# queda entonces con su aspecto de serie, que funciona igual.
configurar_atrium_tema() {
    local origen="$ARCRIS_CONFIG/atrium/arcris-oscuro.css"
    local tema="/usr/local/share/atrium/themes/arcris-oscuro.css"
    local fondo="/usr/share/backgrounds/backgroundarch.jpg"
    local conf="/mnt/etc/atrium-greeter.conf"

    if [ ! -f "$origen" ]; then
        aviso "No se encontró el tema de Atrium en $origen"
        return 1
    fi
    if [ ! -f "$conf" ]; then
        aviso "No está /etc/atrium-greeter.conf (lo trae el paquete atrium)"
        return 1
    fi

    # El tema, fuera de la carpeta del paquete para que una actualización no lo pise
    mkdir -p "/mnt$(dirname "$tema")"
    if ! cp "$origen" "/mnt$tema"; then
        aviso "No se pudo copiar el tema de Atrium"
        return 1
    fi
    chmod a+r "/mnt$tema"

    # El fondo. Sin él el tema se ve igual de oscuro, con el gris liso de esa imagen.
    if [ -f "$ARCRIS_FONDO" ] && mkdir -p "/mnt$(dirname "$fondo")" && cp "$ARCRIS_FONDO" "/mnt$fondo"; then
        chmod a+r "/mnt$fondo"
    else
        aviso "No se pudo copiar el fondo de pantalla: Atrium usará el tema sin imagen de fondo"
        fondo=""
    fi

    # Las dos líneas, al final del archivo. Si ya había alguna activa (no las
    # de ejemplo, que van comentadas), se quita para que no haya dos.
    sed -i -E '/^[[:space:]]*(theme|background-image)[[:space:]]*=/d' "$conf"
    {
        echo ""
        echo "# Puesto por el instalador Arcris: tema oscuro y fondo de pantalla."
        echo "# Para volver al aspecto de serie de Atrium, borra estas líneas."
        echo "theme = $tema"
        [ -n "$fondo" ] && echo "background-image = $fondo"
    } >> "$conf"
    if ! grep -qx "theme = $tema" "$conf"; then
        aviso "No se pudo activar el tema en /etc/atrium-greeter.conf"
        return 1
    fi

    ok "Atrium con el tema oscuro y el fondo de Arcris"
}

# Ly con el dibujo de backgroundarch.jpg en la esquina de abajo a la derecha. Es
# lo que se pone cuando Ly se elige en Extras.
#
# Ly dibuja en la consola de texto: no puede poner una imagen. El tema
# (config/ly/arcris, ver tools/ly-tema/generar.py) trae el dibujo hecho con
# caracteres de colores en varios tamaños, un guion que pone en la consola los
# colores exactos de la imagen y las líneas de /etc/ly/config.ini que cambia.
#
# Aquí se elige el tamaño según la consola de este equipo (pantalla entre 8x16,
# lo que mide la letra de consola que pone el instalador), se copia todo a
# /etc/ly/arcris y se cambian esas líneas. Si ningún tamaño cabe sin tocar el
# cuadro de Ly, o no se sabe el tamaño de la pantalla, se ponen los colores sin
# dibujo.
#
# MUY IMPORTANTE: si Ly no puede leer el dibujo que tiene configurado, no
# arranca, y el equipo se queda sin pantalla de inicio. Por eso el dibujo solo
# se activa después de comprobar que el archivo está copiado y entero, y ante
# cualquier fallo se devuelve config.ini a como estaba.
#
# Devuelve 1 si no se pudo, con Ly en su aspecto de serie.
configurar_ly_tema() {
    local origen="$ARCRIS_CONFIG/ly/arcris"
    local destino="/mnt/etc/ly/arcris"
    local conf="/mnt/etc/ly/config.ini"
    local copia="/mnt/etc/ly/config.ini.antes-de-arcris"
    local ancho alto columnas=0 filas=0 col fil dibujo="" linea clave
    local -a campos vacias
    local entra_c entra_f ultimo

    if [ ! -f "$origen/ajustes.conf" ] || [ ! -f "$origen/inicio.sh" ] || [ ! -f "$origen/entrar.sh" ]; then
        aviso "No se encontró el tema de Ly en $origen"
        return 1
    fi
    if [ ! -f "$conf" ]; then
        aviso "No está /etc/ly/config.ini (lo trae el paquete ly)"
        return 1
    fi

    # Qué dibujo poner. La consola tiene letras de 8x16 píxeles. El dibujo va a
    # 2 columnas del borde derecho y 1 fila del de abajo; el cuadro de Ly, en el
    # centro (unas 51 columnas por 9 filas). De mayor a menor, se usa el primero
    # que no pase del 27 % del ancho de la consola (el menor vale siempre) y que
    # no toque el cuadro: o queda entero a su derecha, o entero por debajo, o lo
    # que coincide con el cuadro es la esquina vacía del dibujo.
    if read -r ancho alto < <(pantalla_tamano); then
        columnas=$((ancho / 8))
        filas=$((alto / 16))
        ultimo="$(grep -E '^[0-9]+ [0-9]+ ' "$origen/variantes.conf" | tail -1 | cut -d' ' -f1)"
        while read -r -a campos; do
            col="${campos[0]:-}"
            fil="${campos[1]:-}"
            vacias=("${campos[@]:2}")
            [[ "$col" =~ ^[0-9]+$ && "$fil" =~ ^[0-9]+$ ]] || continue
            [ -f "$origen/fondo-$col.dur" ] || continue
            [ $((col * 100)) -le $((columnas * 27)) ] || [ "$col" = "$ultimo" ] || continue
            # Tiene que caber en la pantalla, bajo la línea de ayuda de arriba
            [ $((col + 2)) -le "$columnas" ] && [ $((fil + 2)) -le "$filas" ] || continue
            # Columnas y filas del dibujo, desde su esquina de arriba a la izquierda, que caen sobre el cuadro
            entra_c=$((col + 2 + 27 - columnas / 2))
            entra_f=$((fil + 1 + 6 - filas / 2))
            if [ "$entra_c" -le 0 ] || [ "$entra_f" -le 0 ] \
                    || { [ "$entra_f" -le "${#vacias[@]}" ] && [ "$entra_c" -le "${vacias[entra_f - 1]:-0}" ]; }; then
                dibujo="$col"
                break
            fi
        done < "$origen/variantes.conf"
    fi

    # Los archivos del tema
    rm -rf "$destino"
    mkdir -p "$destino"
    if ! cp "$origen/inicio.sh" "$origen/entrar.sh" "$origen/ajustes.conf" "$origen/LEEME.txt" "$destino/"; then
        rm -rf "$destino"
        aviso "No se pudo copiar el tema de Ly"
        return 1
    fi
    chmod 755 "$destino" "$destino/inicio.sh" "$destino/entrar.sh"
    chmod 644 "$destino/ajustes.conf" "$destino/LEEME.txt"
    # Ly lanza cada sesión a través de entrar.sh: si no se pudiera ejecutar,
    # nadie podría iniciar sesión
    if [ ! -x "$destino/entrar.sh" ] || [ ! -x "$destino/inicio.sh" ] \
            || ! cmp -s "$origen/entrar.sh" "$destino/entrar.sh" || ! cmp -s "$origen/inicio.sh" "$destino/inicio.sh"; then
        rm -rf "$destino"
        aviso "Los guiones del tema de Ly no quedaron bien copiados"
        return 1
    fi

    # El dibujo: copiado y comprobado, o no se usa
    if [ -n "$dibujo" ]; then
        if cp "$origen/fondo-$dibujo.dur" "$destino/fondo.dur" \
                && cmp -s "$origen/fondo-$dibujo.dur" "$destino/fondo.dur" \
                && gzip -t "$destino/fondo.dur" 2>/dev/null; then
            chmod 644 "$destino/fondo.dur"
        else
            rm -f "$destino/fondo.dur"
            aviso "No se pudo copiar el dibujo de Ly: se ponen los colores sin dibujo"
            dibujo=""
        fi
    fi

    # Las líneas de config.ini. Las del dibujo, solo si hay dibujo.
    cp "$conf" "$copia" || { rm -rf "$destino"; aviso "No se pudo guardar una copia de /etc/ly/config.ini"; return 1; }
    while IFS= read -r linea; do
        [[ "$linea" =~ ^([a-z_]+)\ =\ (.+)$ ]] || continue
        clave="${BASH_REMATCH[1]}"
        if [ -z "$dibujo" ]; then
            case "$clave" in
                animation) linea="animation = none" ;;
                dur_*|animation_frame_delay|animation_timeout_sec) continue ;;
            esac
        fi
        if grep -q "^$clave = " "$conf"; then
            sed -i "s|^$clave = .*|$linea|" "$conf"
        else
            echo "$linea" >> "$conf"
        fi
        if [ "$(grep -c "^$clave = " "$conf")" != 1 ] || ! grep -qxF "$linea" "$conf"; then
            cp "$copia" "$conf"
            rm -rf "$destino"
            aviso "No se pudo cambiar «$clave» en /etc/ly/config.ini: se deja como estaba"
            return 1
        fi
    done < "$origen/ajustes.conf"

    # Última comprobación: si config.ini pide el dibujo, el dibujo está
    if grep -q '^animation = dur_file$' "$conf" && [ ! -s "$destino/fondo.dur" ]; then
        cp "$copia" "$conf"
        rm -rf "$destino"
        aviso "El dibujo de Ly no quedó en su sitio: se deja Ly como estaba"
        return 1
    fi

    if [ -n "$dibujo" ]; then
        ok "Ly con el dibujo de Arcris (consola de ${columnas}x${filas}: dibujo de $dibujo columnas)"
    elif [ "$filas" -gt 0 ]; then
        ok "Ly con los colores de Arcris, sin dibujo (no cabe junto al cuadro en una consola de ${columnas}x${filas})"
    else
        ok "Ly con los colores de Arcris, sin dibujo (no se pudo saber el tamaño de la pantalla)"
    fi
}

# Lemurs con los colores de Arcris: el gris de backgroundarch.jpg de fondo y el
# azul de Arch de realce. Es lo que se pone cuando Lemurs se elige en Extras.
#
# Lemurs dibuja en la consola de texto y solo deja cambiar colores y textos (ni
# imagen ni dibujos). El tema (config/lemurs/arcris) trae:
#   ajustes.conf            los valores de /etc/lemurs/config.toml que cambia,
#                           cada uno con su sección
#   colores.sh              pone en la consola los dos colores exactos del tema
#   10-arcris-colores.conf  añadido al servicio de Lemurs que ejecuta colores.sh
#
# Lemurs exige que config.toml tenga todas sus opciones: por eso no se sustituye
# el archivo, se cambian esos valores en el que trae el paquete. Si alguno no
# está donde se espera (otra versión de Lemurs), no se toca nada.
#
# Devuelve 1 si no se pudo, con Lemurs en su aspecto de serie.
configurar_lemurs_tema() {
    local origen="$ARCRIS_CONFIG/lemurs/arcris"
    local destino="/mnt/etc/lemurs/arcris"
    local conf="/mnt/etc/lemurs/config.toml"
    local copia="/mnt/etc/lemurs/config.toml.antes-de-arcris"
    local servicio="/mnt/etc/systemd/system/lemurs.service.d"
    local nuevo linea seccion ajuste clave

    if [ ! -f "$origen/ajustes.conf" ] || [ ! -f "$origen/colores.sh" ] || [ ! -f "$origen/10-arcris-colores.conf" ]; then
        aviso "No se encontró el tema de Lemurs en $origen"
        return 1
    fi
    if [ ! -f "$conf" ]; then
        aviso "No está /etc/lemurs/config.toml (lo trae el paquete lemurs)"
        return 1
    fi

    # Los valores de config.toml, en una copia de trabajo: solo se da por buena
    # si se han podido cambiar todos, cada uno una vez y dentro de su sección
    nuevo="$(mktemp)" || return 1
    cp "$conf" "$nuevo"
    while IFS= read -r linea; do
        [[ "$linea" =~ ^(\[[a-z_.]+\])\ \|\ (([a-z_]+)\ =\ .+)$ ]] || continue
        seccion="${BASH_REMATCH[1]}"
        ajuste="${BASH_REMATCH[2]}"
        clave="${BASH_REMATCH[3]}"
        if ! awk -v seccion="$seccion" -v clave="$clave" -v ajuste="$ajuste" '
                /^\[/ { dentro = ($0 == seccion) }
                dentro && $0 ~ ("^" clave "[ \t]*=") { print ajuste; hechos++; next }
                { print }
                END { exit (hechos == 1) ? 0 : 1 }
            ' "$nuevo" > "$nuevo.paso"; then
            rm -f "$nuevo" "$nuevo.paso"
            aviso "config.toml de Lemurs no tiene «$clave» en $seccion: no se cambia nada"
            return 1
        fi
        mv "$nuevo.paso" "$nuevo"
    done < "$origen/ajustes.conf"

    cp "$conf" "$copia" || { rm -f "$nuevo"; aviso "No se pudo guardar una copia de /etc/lemurs/config.toml"; return 1; }
    if ! cat "$nuevo" > "$conf"; then
        cp "$copia" "$conf"
        rm -f "$nuevo"
        aviso "No se pudo escribir /etc/lemurs/config.toml: se deja como estaba"
        return 1
    fi
    rm -f "$nuevo"

    # Los dos colores exactos: el guion y el añadido al servicio que lo ejecuta.
    # Sin ellos Lemurs funciona igual, con negro y cian en su lugar.
    rm -rf "$destino"
    mkdir -p "$destino" "$servicio"
    if cp "$origen/colores.sh" "$origen/LEEME.txt" "$destino/" && chmod 755 "$destino" "$destino/colores.sh" \
            && cp "$origen/10-arcris-colores.conf" "$servicio/10-arcris-colores.conf" \
            && chmod 644 "$destino/LEEME.txt" "$servicio/10-arcris-colores.conf"; then
        ok "Lemurs con los colores de Arcris"
    else
        rm -f "$servicio/10-arcris-colores.conf"
        aviso "Lemurs queda con el tema, pero sin sus dos colores exactos (se verán negro y cian)"
    fi
}

# ------------------------------------------------------------------------------------------------
# Gestor de inicio (pantalla de inicio de sesión)
# ------------------------------------------------------------------------------------------------
# DISPLAY_MANAGER (elegido en Extras): auto | sddm | lightdm | atrium | ly | lemurs
#
#   auto   se queda el que instala cada escritorio (GDM en GNOME, SDDM en KDE, Ly en
#          los gestores de ventanas…), con el tema de Arcris si ese gestor tiene uno
#   otro   se instala el elegido, con su tema. El del escritorio NO se desinstala:
#          solo se desactiva su servicio y se activa el del elegido.
#
# El tema es el mismo en los dos casos: da igual que el gestor de inicio lo haya
# elegido el usuario o lo haya traído el escritorio.
#   Ly        dibujo de Arcris en la consola      (configurar_ly_tema)
#   SDDM      tema Silent                         (configurar_sddm_silent)
#   LightDM   tema reactive                       (configurar_lightdm_reactive)
#   Lemurs    colores de Arcris                   (configurar_lemurs_tema)
#   Atrium    tema oscuro                         (configurar_atrium_tema)
#   GDM, COSMIC y Pantheon llevan su propia pantalla y no se tocan.

# Servicios de los gestores de inicio que puede dejar activados un escritorio
GESTORES_INICIO_SERVICIOS="gdm.service sddm.service lightdm.service lxdm.service cosmic-greeter.service ly@tty1.service ly.service lemurs.service atrium.service"

# Pone el tema de Arcris al gestor de inicio que dejó activado el escritorio o
# el gestor de ventanas (DISPLAY_MANAGER="auto"). No instala ni cambia de gestor
# de inicio: solo le da el mismo aspecto que tendría si se hubiera elegido en
# Extras. Si el tema no se puede poner, el gestor se queda como lo dejó el
# escritorio, que funciona igual.
aplicar_tema_al_gestor_del_escritorio() {
    local servicio
    for servicio in ly@tty1.service ly.service sddm.service lightdm.service; do
        en_chroot "systemctl is-enabled --quiet $servicio" 2>/dev/null || continue
        case "$servicio" in
            ly*)
                configurar_ly_tema || aviso "Ly se queda con su aspecto de serie"
                ;;
            sddm*)
                configurar_sddm_silent || aviso "SDDM se queda con su tema de serie en lugar del tema Silent"
                ;;
            lightdm*)
                # Pantheon trae su propia pantalla de inicio, que es parte del escritorio
                if grep -q '^greeter-session=.*pantheon' /mnt/etc/lightdm/lightdm.conf 2>/dev/null \
                        || en_chroot "pacman -Q lightdm-pantheon-greeter >/dev/null 2>&1"; then
                    info "LightDM se queda con la pantalla de inicio de Pantheon"
                else
                    configurar_lightdm_reactive || aviso "LightDM se queda con slick-greeter en lugar del tema reactive"
                fi
                ;;
        esac
        return 0
    done
    info "El gestor de inicio de este escritorio no tiene tema de Arcris: se deja como viene"
}

configurar_gestor_inicio() {
    local servicio=""

    case "$DISPLAY_MANAGER" in
        "auto"|"")
            info "Gestor de inicio: el propio del escritorio (automático)"
            aplicar_tema_al_gestor_del_escritorio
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
            # Con el tema Silent; si no se puede, con el de serie de SDDM
            configurar_sddm_silent || aviso "SDDM se queda con su tema de serie en lugar del tema Silent"
            servicio="sddm.service"
            ;;
        "lightdm")
            install_pacman_chroot_with_retry "lightdm" || return 1
            # Con el tema reactive; si no se puede, con slick-greeter como hasta ahora
            if ! configurar_lightdm_reactive; then
                aviso "LightDM se queda con slick-greeter en lugar del tema reactive"
                install_pacman_chroot_with_retry "lightdm-slick-greeter" || return 1
                configurar_lightdm_slick
            fi
            servicio="lightdm.service"
            ;;
        "ly")
            install_pacman_chroot_with_retry "ly" || return 1
            # Con el dibujo de Arcris; si no se puede, con el aspecto de serie de Ly
            configurar_ly_tema || aviso "Ly se queda con su aspecto de serie"
            servicio="ly@tty1.service"
            ;;
        "lemurs")
            install_pacman_chroot_with_retry "lemurs" || return 1
            # Con los colores de Arcris; si no se puede, con el aspecto de serie de Lemurs
            configurar_lemurs_tema || aviso "Lemurs se queda con su aspecto de serie"
            servicio="lemurs.service"
            ;;
        "atrium")
            # Atrium solo está en AUR
            install_yay_chroot_with_retry "atrium" || return 1
            # Con el tema oscuro; si no se puede, con el aspecto de serie de Atrium
            configurar_atrium_tema || aviso "Atrium se queda con su aspecto de serie"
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
