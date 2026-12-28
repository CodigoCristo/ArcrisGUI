#ifndef PARTITION_MANUAL_H
#define PARTITION_MANUAL_H

#include <gtk/gtk.h>

/*
 * Particionado manual: enlace entre el instalador y el editor de particiones
 * (pe-window.c). El editor NO toca el disco; cada cambio del diseño se
 * refleja en variables.sh con las variables de abajo (siempre que haya una
 * partición raíz) para que los scripts bash lo apliquen al instalar.
 *
 * Variables generadas (bloque delimitado por marcas en variables.sh):
 *
 *   MANUAL_TABLE_TYPE      "gpt" | "mbr"
 *   MANUAL_DISK_SIZE_MIB   tamaño del disco (MiB) con el que se hizo el diseño
 *
 *   MANUAL_REPARTITION     qué hay que hacer con la tabla de particiones:
 *       "no"       el diseño son exactamente las particiones que YA hay en el
 *                  disco: no tocar la tabla; solo formatear las marcadas y montar.
 *       "partial"  se conservan algunas particiones del disco (campo origen
 *                  con número) y el resto cambia: eliminar las de
 *                  MANUAL_DELETE_PARTITIONS, ampliar las conservadas que hayan
 *                  crecido y crear las de origen "new" en su inicio_MiB.
 *                  La tabla NO se recrea.
 *       "full"     no se conserva nada: borrar el disco y crear la tabla
 *                  completa tal como se describe.
 *
 *   MANUAL_DELETE_PARTITIONS=( 2 4 )
 *       Números de las particiones actuales del disco que hay que eliminar
 *       (las que ya no aparecen conservadas en el diseño). Vacío si ninguna.
 *
 *   MANUAL_PARTITIONS=( "numero|tipo|tamano_MiB|sistema|montaje|etiqueta|cifrado|grupo_LVM|formatear|inicio_MiB|origen" ... )
 *       numero     número de partición (1, 2...; las lógicas MBR empiezan en 5)
 *       tipo       primary | extended | logical
 *       tamano_MiB tamaño en MiB; van en el orden en que ocupan el disco
 *       sistema    ext4 | btrfs | xfs | swap | fat32 | ntfs | lvm | none
 *                  (lvm = volumen físico LVM; none = partición extendida)
 *       montaje    /, /home, /boot/efi... o "none"
 *       etiqueta   etiqueta del sistema de archivos (puede ir vacía)
 *       cifrado    yes | no  (LUKS)
 *       grupo_LVM  nombre del grupo al que pertenece el volumen físico, o vacío
 *       formatear  yes | no. "no" = partición existente que se usa tal cual,
 *                  conservando sus datos (solo posible si origen es un número).
 *                  Con formatear=no, `sistema` es el que ya tiene la partición.
 *                  y puede ser uno que el editor no maneja (p. ej. "exfat",
 *                  "crypto_LUKS") o "unknown" si no tiene ninguno.
 *       inicio_MiB posición donde empieza la partición, en MiB desde el
 *                  principio del disco. Puede haber espacio libre antes de
 *                  una partición o entre dos. 0 = al principio del disco: el
 *                  script debe alinearla a 1 MiB (y, si hace falta, acortar
 *                  la última para que no pase del final del disco).
 *       origen     número de la partición actual del disco que se conserva en
 *                  ese sitio, o "new" si hay que crearla. Una conservada
 *                  empieza donde empezaba y puede ser más grande que antes
 *                  (hay que ampliarla, sin perder datos), nunca más pequeña.
 *                  Para las "new", `numero` es el que previsiblemente
 *                  asignará parted; conviene localizarla por su inicio_MiB.
 *
 *   MANUAL_PARTITION_KEYS=( "clave" ... )
 *       Clave LUKS de cada partición, en el mismo orden que MANUAL_PARTITIONS
 *       (cadena vacía si esa partición no se cifra).
 *
 *   MANUAL_VG_NAME         nombre del grupo de volúmenes, o vacío si no hay LVM
 *
 *   MANUAL_LVS=( "nombre|tamano_MiB|sistema|montaje|etiqueta|cifrado" ... )
 *       Volúmenes lógicos del grupo, en orden.
 *
 *   MANUAL_LV_KEYS=( "clave" ... )
 *       Clave LUKS de cada volumen lógico, mismo orden que MANUAL_LVS.
 */

typedef void (*PartitionManualFunc)(gpointer user_data);

/* Una partición, leída del disco o del diseño del editor */
typedef struct {
    gint     number;
    gint64   start_mib;   /* inicio, en MiB desde el principio del disco */
    gint64   size_mib;
    gchar   *fs;          /* ext4, vfat, swap, lvm... (puede ser NULL o vacío) */
    gchar   *label;
    gchar   *mount;       /* punto de montaje; solo en el diseño del editor */
    gboolean extended;    /* partición extendida (contenedor MBR) */
    gboolean logical;
    gboolean encrypted;
    gboolean kept;        /* existe ya en el disco y no se formatea */
} PartitionManualPart;

void partition_manual_part_free(gpointer part);

/* Tamaño del disco en MiB. 0 si no se puede leer. */
gint64 partition_manual_disk_size_mib(const gchar *disk_path);

/* Particiones que el disco tiene ahora mismo (PartitionManualPart*), en el
 * orden en que lo ocupan. Nunca NULL; vacío si no hay o no se puede leer.
 * Liberar con g_ptr_array_unref(). */
GPtrArray *partition_manual_read_disk(const gchar *disk_path, gboolean *is_gpt);

/* Particiones que quedarán según el diseño del editor, o NULL si no hay un
 * diseño instalable. Liberar con g_ptr_array_unref(). */
GPtrArray *partition_manual_get_plan(void);

/* Devuelve el editor para `disk_path`, listo para incrustarlo (p. ej. como
 * hijo de un AdwNavigationPage). Mientras el disco no cambie se devuelve el
 * mismo widget, con su diseño; con otro disco se crea uno nuevo.
 *   on_changed  el diseño cambió (ya está reflejado en variables.sh)
 *   on_back     el usuario pulsó el botón de volver del editor */
GtkWidget *partition_manual_get_editor(const gchar *disk_path,
                                       PartitionManualFunc on_changed,
                                       PartitionManualFunc on_back,
                                       gpointer user_data);

/* TRUE si el diseño actual tiene una partición raíz («/»). */
gboolean partition_manual_is_configured(void);

/* Descarta el diseño y sus variables (p. ej. al cambiar de disco). */
void partition_manual_reset(void);

/* El idioma de la aplicación cambió: retraduce el editor si existe. */
void partition_manual_update_language(void);

#endif /* PARTITION_MANUAL_H */
