#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

/*
 * Editor de particiones: widget donde el usuario diseña la tabla de
 * particiones completa del disco elegido (particiones, LVM, cifrado).
 * Se incrusta como página del AdwNavigationView de la página de discos.
 *
 * NO toca el disco: solo mantiene el diseño en memoria. Cada vez que el
 * diseño cambia avisa con el callback "changed"; quien lo recibe pide el
 * texto de las variables con pe_window_build_variables() y lo guarda.
 */

#define PE_TYPE_WINDOW (pe_window_get_type ())

G_DECLARE_FINAL_TYPE (PeWindow, pe_window, PE, WINDOW, AdwBin)

typedef void (*PeWindowFunc) (PeWindow *win, gpointer user_data);

/* disk_path: p. ej. "/dev/sda".  total_mib: tamaño del disco en MiB.
 * is_uefi: TRUE si el equipo arrancó en modo UEFI.
 * Devuelve un widget con referencia flotante. */
PeWindow *pe_window_new (const char *disk_path,
                         gint64      total_mib,
                         gboolean    is_uefi);

/* Una partición que ya existe en el disco. */
typedef struct
{
  int         number;     /* número real (sda3 -> 3)                        */
  gint64      start_mib;  /* dónde empieza en el disco (MiB)                */
  gint64      size_mib;
  const char *fs;         /* como lo nombra blkid: "ext4", "vfat", ""...    */
  const char *label;
  gboolean    extended;   /* partición extendida MBR (contenedor)           */
  gboolean    logical;    /* partición lógica MBR (dentro de la extendida)  */
} PeExistingPart;

/* Muestra la estructura real del disco en lugar de la propuesta inicial.
 * `parts` va en el orden en que ocupan el disco. Mientras el usuario no
 * cambie esa estructura, las particiones se pueden conservar sin formatear. */
void pe_window_load_existing (PeWindow             *win,
                              gboolean              is_gpt,
                              const PeExistingPart *parts,
                              guint                 n_parts);

/* Se llama cada vez que cambia el diseño. */
void pe_window_set_changed_callback (PeWindow     *win,
                                     PeWindowFunc  callback,
                                     gpointer      user_data);

/* Se llama cuando el usuario pulsa el botón de volver. */
void pe_window_set_back_callback (PeWindow     *win,
                                  PeWindowFunc  callback,
                                  gpointer      user_data);

/* TRUE si el diseño tiene una partición o volumen montado en «/». */
gboolean pe_window_has_root (PeWindow *win);

/* TRUE si el diseño se puede instalar: tiene raíz y ningún error (partición
 * EFI en UEFI, tabla acorde con el modo de arranque, claves de cifrado
 * válidas, /boot si la raíz está cifrada…). El motivo se muestra en la
 * franja superior del editor. */
gboolean pe_window_is_valid (PeWindow *win);

/* Vuelve a poner todos los textos en el idioma actual de la aplicación. */
void pe_window_update_language (PeWindow *win);

/* Bloque de líneas bash (MANUAL_*) que describe el diseño actual.
 * Devuelve una cadena nueva; ver el formato en partition_manual.h. */
char *pe_window_build_variables (PeWindow *win);

G_END_DECLS
