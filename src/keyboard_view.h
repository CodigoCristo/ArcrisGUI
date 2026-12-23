#ifndef KEYBOARD_VIEW_H
#define KEYBOARD_VIEW_H

#include <gtk/gtk.h>

/* Visor de distribuciones de teclado propio del instalador.
 *
 * Dibuja un teclado de 105 teclas con los símbolos que produce cada tecla en
 * la distribución pedida (normal, Mayús, AltGr y AltGr+Mayús), ilumina las
 * teclas mientras se pulsan y muestra el texto que se va escribiendo.
 *
 * Los símbolos salen de libxkbcommon (la misma base de datos que usan Xorg y
 * Wayland: xkeyboard-config), así que sirve para cualquier distribución que
 * exista en el sistema y no depende de ningún programa externo. */

/* Abre el visor en una ventana propia, modal sobre la ventana de `parent`.
 * Además del dibujo tiene un campo que muestra lo que se escribe, traducido
 * con la distribución pedida (no con la que tenga activa la sesión).
 *   layout   nombre XKB de la distribución: "es", "latam", "us", "ru"…
 *   variant  variante opcional ("dvorak", "nodeadkeys"…), o NULL
 * Devuelve FALSE si la distribución no existe (no se abre nada). */
gboolean keyboard_view_present(GtkWidget *parent, const char *layout, const char *variant);

#endif
