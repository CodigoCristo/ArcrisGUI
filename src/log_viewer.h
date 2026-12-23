#ifndef LOG_VIEWER_H
#define LOG_VIEWER_H

#include <gtk/gtk.h>

/* Visor del registro de la instalación (~/install.log).
 *
 * El archivo es la salida de la terminal tal cual, con sus colores y emojis,
 * así que se vuelca en una terminal de solo lectura y se ve igual que durante
 * la instalación. Lleva un buscador de palabras para localizar rápido un
 * error o el paquete que falló. */

/* Abre el visor como diálogo sobre la ventana de `parent`. */
void log_viewer_present(GtkWidget *parent);

#endif
