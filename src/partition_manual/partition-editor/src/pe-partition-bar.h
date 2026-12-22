#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define PARTITION_TYPE_BAR (partition_bar_get_type ())

G_DECLARE_FINAL_TYPE (PartitionBar, partition_bar, PARTITION, BAR, GtkWidget)

typedef struct
{
  char     *name;       /* etiqueta del segmento, ej. "Raíz"        */
  double    fraction;   /* 0.0 .. 1.0, proporción respecto al total */
  GdkRGBA   color;
  gboolean  free_space; /* TRUE = espacio libre (no seleccionable)  */

  /* Subdivisiones dibujadas DENTRO del segmento (p. ej. volúmenes lógicos
   * dentro de un volumen físico LVM, o particiones lógicas dentro de una
   * partición extendida MBR), como bloques redondeados con margen.
   * Fracciones del ANCHO INTERIOR del segmento, de izquierda a derecha; el
   * resto queda con el color del segmento (espacio libre del volumen).
   *
   *   sub_ids[j]        identificador del bloque (la ventana lo usa para
   *                     saber qué volumen lógico es; 0 no es válido).
   *   sub_resizable[j]  TRUE si el borde derecho del bloque cae dentro de
   *                     este segmento y por tanto se puede arrastrar. */
  double   *sub_fractions;
  GdkRGBA  *sub_colors;
  guint    *sub_ids;
  gboolean *sub_resizable;
  guint     n_subs;
} PartitionSegment;

/*
 * Señales:
 *   "selection-changed" (int index)
 *   "segment-resized"   (int index, double fraction)
 *       Se emite mientras el usuario arrastra el borde derecho de un
 *       segmento. `fraction` es el tamaño pedido (0..1 del disco).
 *   "sub-selected"      (guint id)
 *       El usuario hizo clic en un bloque interno (volumen lógico).
 *   "resize-started"    ()
 *       El usuario empieza a arrastrar un borde (antes del primer
 *       "segment-resized" / "sub-resized" de ese arrastre).
 *   "sub-resized"       (int index, guint id, double fraction)
 *       El usuario arrastra el borde derecho de un bloque interno.
 *       `fraction` (0..1) es la posición pedida del borde respecto al ANCHO
 *       INTERIOR del segmento `index`.
 *
 * Quien escucha decide el valor final y vuelve a llamar a set_segments().
 */

PartitionBar *partition_bar_new               (void);
void          partition_bar_set_segments      (PartitionBar     *self,
                                                PartitionSegment *segments,
                                                guint             n_segments);
int           partition_bar_get_selected      (PartitionBar *self);
void          partition_bar_set_selected      (PartitionBar *self,
                                                int           index);
guint         partition_bar_get_selected_sub  (PartitionBar *self);
void          partition_bar_set_selected_sub  (PartitionBar *self,
                                                guint         id);

G_END_DECLS
