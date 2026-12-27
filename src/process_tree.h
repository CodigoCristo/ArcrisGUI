#ifndef PROCESS_TREE_H
#define PROCESS_TREE_H

#include <glib.h>

/*
 * Pausa y reanudación de un proceso con todos sus descendientes.
 *
 * Lo usa la página de instalación para el botón «Pausar». El script de
 * instalación no es un solo proceso sino una cadena:
 *
 *     script → bash install.sh → sudo → bash install.sh (root) → pacstrap → pacman…
 *
 * Pausar es enviar SIGSTOP a todos; reanudar, SIGCONT. Parte de la cadena es
 * de root (lo que cuelga de sudo): a esos procesos el programa no puede
 * enviarles señales, así que se las manda con «sudo -n kill», el mismo sudo
 * sin contraseña que ya necesita install.sh para funcionar.
 */

/*
 * Detiene el proceso «root» y todos sus descendientes.
 * Devuelve TRUE si al terminar están detenidos todos los que hacen el trabajo
 * (a sudo y a script no se les envía la señal: se detienen solos al ver
 * detenido a su proceso hijo; el porqué está en process_tree.c).
 */
gboolean process_tree_pause(GPid root, GError **error);

/*
 * Reanuda los procesos detenidos del árbol de «root», un nivel por llamada:
 * solo los que no tienen ningún antepasado detenido.
 * Devuelve cuántos procesos detenidos encontró (0 = ya estaba todo en marcha).
 *
 * Hay que llamarla varias veces, dejando pasar un momento entre una y otra,
 * hasta que devuelva 0 varias veces seguidas. Por qué va por niveles está
 * explicado en process_tree.c.
 */
guint process_tree_resume(GPid root);

/* Cuántos procesos tiene ahora el árbol de «root» (0 si ya no existe). */
guint process_tree_size(GPid root);

#endif /* PROCESS_TREE_H */
