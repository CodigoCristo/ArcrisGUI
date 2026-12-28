# ================================================================================================
# lib/progreso.sh — Avisa a la pantalla de instalación del programa de por qué paso va
# ================================================================================================
# Solo define funciones; no hace nada al cargarse.
#
# El programa pasa la ruta de un archivo en ARCRIS_PROGRESS_FILE y lee las líneas
# que se van añadiendo:
#     STEPS|título 1|título 2|...     lista de pasos (una vez, al empezar)
#     STEP|n                          empieza el paso n (desde 1)
#     DONE                            instalación terminada
# Si ARCRIS_PROGRESS_FILE no está definida (instalador lanzado a mano en una
# terminal) no se escribe nada y todo funciona igual.

# Títulos de los pasos, en el orden en que se ejecutan. Si se cambia un título hay
# que añadir su traducción en src/i18n.c.
ARCRIS_PASOS=(
    "Preparando el LiveCD"
    "Preparando el disco"
    "Instalando el sistema base"
    "Configurando el sistema"
    "Instalando el gestor de arranque"
    "Instalando drivers"
    "Instalando el entorno de escritorio"
    "Instalando aplicaciones"
    "Configurando repositorios"
    "Finalizando la instalación"
)

# Paso opcional: solo aparece si se eligió Plymouth en Extras. Va justo antes
# del último, cuando ya están instalados el kernel, los drivers y el escritorio.
ARCRIS_PASO_PLYMOUTH="Instalando la animación de arranque"

# Ajusta la lista de pasos a lo que se va a instalar. Hay que llamarla antes de
# anunciar_pasos, con las variables del programa ya cargadas.
preparar_pasos() {
    if [ "${PLYMOUTH:-none}" != "none" ]; then
        local ultimo=$(( ${#ARCRIS_PASOS[@]} - 1 ))
        ARCRIS_PASOS=("${ARCRIS_PASOS[@]:0:ultimo}" "$ARCRIS_PASO_PLYMOUTH" "${ARCRIS_PASOS[ultimo]}")
    fi
}

# Número del paso en curso (para los mensajes de error)
ARCRIS_PASO_ACTUAL=0

_progreso_escribir() {
    if [ -n "${ARCRIS_PROGRESS_FILE:-}" ]; then
        printf '%s\n' "$1" >> "$ARCRIS_PROGRESS_FILE"
    fi
}

# Envía la lista de pasos al programa.
anunciar_pasos() {
    local lista="STEPS" paso
    for paso in "${ARCRIS_PASOS[@]}"; do
        lista="$lista|$paso"
    done
    _progreso_escribir "$lista"
}

# ejecutar_paso <número> <archivo>
# Avisa de que empieza el paso, muestra su cabecera y ejecuta el archivo.
# El archivo se carga con source: comparte variables y funciones con el resto,
# y un "exit" o un "fatal" dentro de él detiene toda la instalación.
ejecutar_paso() {
    local numero="$1"
    local archivo="$2"

    ARCRIS_PASO_ACTUAL="$numero"
    _progreso_escribir "STEP|$numero"

    echo ""
    echo -e "${CYAN}════════════════════════════════════════════════════════════════════════${NC}"
    echo -e "${CYAN}  Paso $numero de ${#ARCRIS_PASOS[@]}: ${ARCRIS_PASOS[$((numero - 1))]}${NC}"
    echo -e "${CYAN}════════════════════════════════════════════════════════════════════════${NC}"

    if [ ! -f "$archivo" ]; then
        fatal "Falta un archivo del instalador: $archivo"
    fi

    # shellcheck disable=SC1090
    source "$archivo"
}

# Avisa al programa de que la instalación terminó bien.
progreso_terminado() {
    _progreso_escribir "DONE"
}
