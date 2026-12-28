#ifndef WINDOW_EXTRAS_H
#define WINDOW_EXTRAS_H

#include <gtk/gtk.h>
#include <adwaita.h>

/* Ventana "Extras" de la página 6: bootloader, gestor de inicio y
 * herramientas.  Los cambios solo se aplican al pulsar Guardar.
 *
 * Variables que escribe en variables.sh:
 *   BOOTLOADER="grub|refind|systemd-boot|limine"
 *   SYSTEM_SHELL="bash|dash|ksh|fish|zsh"
 *   DISPLAY_MANAGER="auto|sddm|lightdm|atrium|ly|lemurs"
 *                                     (auto = el propio de cada escritorio)
 *   INSTALL_YAY="true|false"
 *   INSTALL_PARU="true|false"
 *   INSTALL_FLATPAK="true|false"
 */

typedef struct _WindowExtrasData WindowExtrasData;

WindowExtrasData *window_extras_get_instance(void);
WindowExtrasData *window_extras_peek_instance(void);
void window_extras_show(WindowExtrasData *data, GtkWindow *parent);
void window_extras_update_language(WindowExtrasData *data);

/* Nombre para mostrar de una opción guardada: `variable` es "BOOTLOADER",
 * "SYSTEM_SHELL" o "DISPLAY_MANAGER" e `id` su valor ("grub" -> "GRUB",
 * "auto" -> "Automático", ya traducido). Si no se reconoce devuelve `id`. */
const char *window_extras_option_title(const char *variable, const char *id);

/* Escribe los valores por defecto de las variables que aún no existan. */
void window_extras_init_default_variables(void);

#endif /* WINDOW_EXTRAS_H */
