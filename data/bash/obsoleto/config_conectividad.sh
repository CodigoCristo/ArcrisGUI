# ================================================================================================
# FUNCIONES DE CONECTIVIDAD Y REINTENTOS CON LÍMITE PARA PACMAN / PACSTRAP / YAY / AUR
# ================================================================================================
# Reglas comunes a todas las funciones de instalación de este archivo:
#   • Reintentan como máximo ARCRIS_MAX_INTENTOS veces (30 por defecto).
#   • Si el paquete no existe (con internet funcionando) no se reintenta.
#   • Lo que no se pudo instalar queda apuntado en PAQUETES_FALLIDOS y se muestra
#     al final de la instalación con mostrar_paquetes_fallidos.
#   • Devuelven 0 si todo fue bien y 1 si no.
#   • Para lo imprescindible se antepone "esencial": si falla, la instalación se detiene.
#       esencial install_pacstrap_with_retry "base"
#       esencial mkfs.ext4 -F /dev/sda2

ARCRIS_MAX_INTENTOS="${ARCRIS_MAX_INTENTOS:-30}"
PAQUETES_FALLIDOS=()

# Detiene la instalación con un mensaje claro.
# No usar dentro de $( ... ): ahí solo terminaría esa subshell.
fatal() {
    echo ""
    echo -e "${BOLD_RED}✗ ERROR: $*${NC}"
    echo -e "${BOLD_RED}  La instalación se ha detenido.${NC}"
    exit 1
}

# Ejecuta una orden imprescindible; si falla, detiene la instalación.
esencial() {
    "$@" || fatal "Falló un paso imprescindible: $*"
}

# Apunta algo que no se pudo instalar o completar.
_apuntar_fallido() {
    PAQUETES_FALLIDOS+=("$1")
}

# Muestra lo que no se pudo instalar. Se llama al final de la instalación.
mostrar_paquetes_fallidos() {
    if [ ${#PAQUETES_FALLIDOS[@]} -eq 0 ]; then
        echo -e "${GREEN}✓ Todos los paquetes se instalaron correctamente${NC}"
        return 0
    fi

    echo -e "${YELLOW}⚠️  No se pudo instalar o completar (${#PAQUETES_FALLIDOS[@]}):${NC}"
    local fallido
    for fallido in "${PAQUETES_FALLIDOS[@]}"; do
        echo -e "${YELLOW}   • $fallido${NC}"
    done
    echo -e "${CYAN}   Puedes instalarlos a mano después de reiniciar.${NC}"
    return 1
}

# Función para verificar conectividad a internet
check_internet() {
    # Verificación rápida y simple de conectividad
    if ping -c 1 -W 3 8.8.8.8 >/dev/null 2>&1; then
        return 0
    else
        echo -e "${RED}❌ Sin conexión a internet${NC}"
        return 1
    fi
}

# Función para esperar conexión a internet con reintentos limitados (30 intentos)
wait_for_internet() {
    local attempt=1

    while ! check_internet && [ $attempt -le 30 ]; do
        echo -e "${YELLOW}⚠️  Intento #$attempt - Sin conexión a internet${NC}"
        echo -e "${CYAN}🔄 Reintentando en 10 segundos...${NC}"
        echo ""
        echo -e "${BLUE}🔧 DIAGNÓSTICOS RECOMENDADOS:${NC}"
        echo -e "${BLUE}   1. ${YELLOW}Reiniciar Servicios:${NC}"
        echo -e "${BLUE}      • systemctl restart NetworkManager${NC}"
        echo -e "${BLUE}      • systemctl restart dhcpcd${NC}"
        echo -e "${BLUE}      • ip link set [interfaz] up${NC}"
        echo ""
        echo -e "${BLUE}   2. ${YELLOW}Router/Módem:${NC}"
        echo -e "${BLUE}      • Reiniciar router (desconectar 30 seg)${NC}"
        echo -e "${BLUE}      • Verificar que otros dispositivos tengan internet${NC}"
        echo -e "${BLUE}      • Contactar ISP si el problema persiste${NC}"
        echo ""
        echo -e "${GREEN}⏳ La instalación continuará automáticamente cuando se restablezca la conexión${NC}"
        echo -e "${CYAN}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"

        # Mostrar comando útil para verificar conectividad manualmente
        if [ $((attempt % 3)) -eq 0 ]; then
            echo -e "${BLUE}💡 Revisa usando el comando manual: ping -c 3 www.google.com${NC}"
        fi

        sleep 10
        ((attempt++))

        # Limpiar pantalla cada 5 intentos para evitar saturación
        if (( attempt % 5 == 0 )); then
            clear
            echo -e "${YELLOW}🌐 ESPERANDO CONEXIÓN A INTERNET${NC}"
            echo -e "${CYAN}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
            echo -e "${YELLOW}⏱️  Intento #$attempt - Tiempo transcurrido: $((attempt * 10)) segundos${NC}"
            echo ""
        fi
    done

    # Si superó los 30 intentos sin conexión
    if [ $attempt -gt 30 ]; then
        echo -e "${RED}❌ ERROR: No se pudo establecer conexión a internet después de 30 intentos${NC}"
        echo -e "${YELLOW}⚠️  La instalación no puede continuar sin conexión a internet${NC}"
        return 1
    fi

    # Había conexión desde el primer momento: seguir sin mensajes ni esperas
    if [ $attempt -eq 1 ]; then
        return 0
    fi

    echo -e "${GREEN}🎉 ¡CONEXIÓN A INTERNET RESTABLECIDA!${NC}"
    echo -e "${CYAN}⏰ Continuando con la instalación...${NC}"
    echo -e "${CYAN}━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━${NC}"
    sleep 3
    clear
}

# ------------------------------------------------------------------------------------------------
# Núcleo de los reintentos
# ------------------------------------------------------------------------------------------------
# _reintentar <descripción> <comprobación> <orden> [argumentos...]
#   descripción   texto que se muestra en cada intento
#   comprobación  función que devuelve 1 si no tiene sentido reintentar (paquete
#                 inexistente); cadena vacía para reintentar siempre
#   orden         lo que se ejecuta en cada intento
# Devuelve 0 si la orden terminó bien y 1 si se agotaron los intentos o no existe.
# Sin internet tras la espera de wait_for_internet, detiene la instalación.
_reintentar() {
    local descripcion="$1"
    local comprobacion="$2"
    shift 2
    local intento=1

    while [ "$intento" -le "$ARCRIS_MAX_INTENTOS" ]; do
        echo -e "${CYAN}🔄 Intento #$intento de $ARCRIS_MAX_INTENTOS: $descripcion${NC}"

        # Verificar conectividad antes del intento
        wait_for_internet || fatal "Sin conexión a internet: la instalación no puede continuar"

        if "$@"; then
            return 0
        fi

        echo -e "${YELLOW}⚠️  Falló: $descripcion (intento #$intento)${NC}"

        if [ -n "$comprobacion" ] && ! "$comprobacion"; then
            echo -e "${RED}✗ No existe o no se puede resolver: no se reintenta${NC}"
            return 1
        fi

        intento=$((intento + 1))
        if [ "$intento" -le "$ARCRIS_MAX_INTENTOS" ]; then
            echo -e "${CYAN}🔄 Reintentando en 5 segundos...${NC}"
            sleep 5
        fi
    done

    echo -e "${RED}❌ Se agotaron los $ARCRIS_MAX_INTENTOS intentos: $descripcion${NC}"
    return 1
}

# Comprobaciones de existencia. Leen la variable "package" de la función que
# llamó a _reintentar (en bash las variables locales son visibles en las
# funciones llamadas).

# ¿pacman del LiveCD puede resolver el paquete? (para pacstrap y pacman local)
_existe_pacman_live() {
    # shellcheck disable=SC2086  # puede traer varios paquetes separados por espacios
    pacman -Sp $package >/dev/null 2>&1
}

# ¿pacman del sistema instalado puede resolver el paquete?
_existe_pacman_chroot() {
    chroot /mnt /bin/bash -c "pacman -Sp $package >/dev/null 2>&1"
}

# ¿Existe en AUR? Solo responde "no" si AUR contesta y dice que no hay resultados;
# si AUR no contesta se supone que sí, para seguir reintentando.
_existe_aur() {
    local nombre respuesta
    for nombre in $package; do
        respuesta=$(curl -gfsS --max-time 20 "https://aur.archlinux.org/rpc/v5/info?arg[]=$nombre" 2>/dev/null) || continue
        case "$respuesta" in
            *'"resultcount":0'*) return 1 ;;
        esac
    done
    return 0
}

# ¿Existe en los repositorios del sistema instalado o en AUR? (para yay)
_existe_repos_o_aur() {
    local nombre respuesta
    for nombre in $package; do
        chroot /mnt /bin/bash -c "pacman -Sp $nombre >/dev/null 2>&1" && continue
        respuesta=$(curl -gfsS --max-time 20 "https://aur.archlinux.org/rpc/v5/info?arg[]=$nombre" 2>/dev/null) || continue
        case "$respuesta" in
            *'"resultcount":0'*) return 1 ;;
        esac
    done
    return 0
}

# ------------------------------------------------------------------------------------------------
# Actualizaciones
# ------------------------------------------------------------------------------------------------

# Función para actualizar sistema con pacman en chroot
update_system_chroot() {
    echo -e "${GREEN}🔄 Actualizando sistema en chroot con pacman${NC}"

    if _reintentar "actualizar sistema (pacman -Syu)" "" \
            chroot /mnt /bin/bash -c "pacman -Syu --noconfirm"; then
        echo -e "${GREEN}✅ Sistema actualizado correctamente${NC}"
        return 0
    fi

    _apuntar_fallido "actualización del sistema (pacman -Syu)"
    return 1
}

# Función para actualizar repositorios con pacman en el LiveCD
update_repositories() {
    echo -e "${GREEN}🔄 Actualizando repositorios con pacman${NC}"

    if _reintentar "actualizar repositorios (pacman -Syy)" "" pacman -Syy; then
        echo -e "${GREEN}✅ Repositorios actualizados correctamente${NC}"
        return 0
    fi

    _apuntar_fallido "actualización de repositorios del LiveCD (pacman -Syy)"
    return 1
}

# ------------------------------------------------------------------------------------------------
# Instalación de paquetes
# ------------------------------------------------------------------------------------------------

# Función para instalar paquete con pacstrap
install_pacstrap_with_retry() {
    local package="$1"

    if [[ -z "$package" ]]; then
        echo -e "${RED}❌ Error: No se especificó paquete para pacstrap${NC}"
        return 1
    fi

    echo -e "${GREEN}📦 Instalando: ${YELLOW}$package${GREEN} con pacstrap${NC}"

    if _reintentar "pacstrap /mnt $package" _existe_pacman_live \
            pacstrap /mnt "$package"; then
        echo -e "${GREEN}✅ $package instalado correctamente con pacstrap${NC}"
        return 0
    fi

    _apuntar_fallido "$package (pacstrap)"
    return 1
}

# Función para instalar paquete con pacman en chroot
install_pacman_chroot_with_retry() {
    local package="$1"
    local extra_args="${2:-}"

    if [[ -z "$package" ]]; then
        echo -e "${RED}❌ Error: No se especificó paquete para pacman chroot${NC}"
        return 1
    fi

    echo -e "${GREEN}📦 Instalando: ${YELLOW}$package${GREEN} con pacman en chroot${NC}"

    if _reintentar "pacman -S $package" _existe_pacman_chroot \
            chroot /mnt /bin/bash -c "pacman -S $package $extra_args --noconfirm"; then
        echo -e "${GREEN}✅ $package instalado correctamente con pacman en chroot${NC}"
        return 0
    fi

    _apuntar_fallido "$package (pacman)"
    return 1
}

# Función para instalar paquete con yay en chroot
install_yay_chroot_with_retry() {
    local package="$1"
    local extra_args="${2:-}"
    local user="$USER"

    if [[ -z "$package" ]]; then
        echo -e "${RED}❌ Error: No se especificó paquete para yay chroot${NC}"
        return 1
    fi

    echo -e "${GREEN}📦 Instalando: ${YELLOW}$package${GREEN} con yay en chroot${NC}"

    if _reintentar "yay -S $package" _existe_repos_o_aur \
            chroot /mnt /bin/bash -c "sudo -u $user yay -S $package $extra_args --noansweredit --noconfirm --needed"; then
        echo -e "${GREEN}✅ $package instalado correctamente con yay en chroot${NC}"
        return 0
    fi

    _apuntar_fallido "$package (yay)"
    return 1
}

# Un intento de compilar un paquete de AUR con makepkg. Empieza limpiando lo que
# pudiera quedar de un intento anterior.
_aur_clonar_y_compilar() {
    chroot /mnt bash -c "rm -rf /tmp/$package; cd /tmp && git clone https://aur.archlinux.org/$package.git && cd $package && chown -R $USER:$USER . && su $USER -c 'makepkg -si --noconfirm'"
}

# Función para instalar paquete de AUR con makepkg (sin yay)
install_aur_with_retry() {
    local package="$1"

    if [[ -z "$package" ]]; then
        echo -e "${RED}❌ Error: No se especificó paquete AUR${NC}"
        return 1
    fi

    echo -e "${GREEN}📦 Instalando paquete AUR: ${YELLOW}$package${GREEN} desde AUR${NC}"

    if _reintentar "AUR $package (makepkg)" _existe_aur _aur_clonar_y_compilar; then
        echo -e "${GREEN}✅ $package instalado correctamente desde AUR${NC}"
        sleep 2
        return 0
    fi

    # Limpiar directorio en caso de fallo
    chroot /mnt bash -c "rm -rf /tmp/$package" 2>/dev/null || true
    _apuntar_fallido "$package (AUR)"
    return 1
}

# Función para instalar paquete localmente en LiveCD
install_pacman_livecd_with_retry() {
    local package="$1"

    if [[ -z "$package" ]]; then
        echo -e "${RED}❌ Error: No se especificó paquete para pacman LiveCD${NC}"
        return 1
    fi

    echo -e "${GREEN}📦 Instalando: ${YELLOW}$package${GREEN} con pacman en LiveCD${NC}"

    if _reintentar "pacman -Syy $package (LiveCD)" _existe_pacman_live \
            pacman -Syy "$package" --noconfirm --disable-download-timeout; then
        echo -e "${GREEN}✅ $package instalado correctamente en LiveCD${NC}"
        return 0
    fi

    _apuntar_fallido "$package (LiveCD)"
    return 1
}

# Función para ejecutar un comando con reintentos y verificación de internet
run_command_with_retry() {
    local cmd="$1"

    if [[ -z "$cmd" ]]; then
        echo -e "${RED}❌ Error: No se especificó comando${NC}"
        return 1
    fi

    echo -e "${GREEN}🔄 Ejecutando: ${YELLOW}$cmd${NC}"

    if _reintentar "$cmd" "" eval "$cmd"; then
        echo -e "${GREEN}✅ Comando ejecutado correctamente${NC}"
        return 0
    fi

    _apuntar_fallido "comando: $cmd"
    return 1
}

# ================================================================================================


# Función para instalar un paquete con pacman -U con reintentos ante fallo de red
install_pacman_url_with_retry() {
    local url="$1"
    local pkg_name
    pkg_name=$(basename "$url")

    echo -e "${CYAN}  → Instalando $pkg_name${NC}"

    if _reintentar "pacman -U $pkg_name" "" pacman -U --noconfirm "$url"; then
        echo -e "${GREEN}  ✓ $pkg_name instalado correctamente${NC}"
        return 0
    fi

    _apuntar_fallido "$pkg_name (pacman -U)"
    return 1
}
