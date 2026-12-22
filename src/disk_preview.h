#ifndef DISK_PREVIEW_H
#define DISK_PREVIEW_H

#include <gtk/gtk.h>

/*
 * Vista previa del disco para el resumen: una barra con las particiones que
 * el disco tiene ahora y otra con las que tendrá después de instalar, cada
 * una con su leyenda. Solo lee; no modifica nada.
 */

/* Crea el widget, vacío. */
GtkWidget *disk_preview_new(void);

/* Vuelve a leer el disco y las opciones de particionado (de las variables en
 * memoria y, en modo manual, del editor) y redibuja las dos barras. */
void disk_preview_update(GtkWidget *preview, const gchar *disk_path);

#endif /* DISK_PREVIEW_H */
