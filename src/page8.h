#ifndef PAGE8_H
#define PAGE8_H

#include <gtk/gtk.h>
#include <adwaita.h>
#include <vte/vte.h>

/*
 * Página 8: instalación.
 *
 * Muestra el título, el paso actual, una barra de progreso y la lista de
 * pasos; un botón alterna la lista con el registro detallado (la terminal
 * donde corre install.sh).
 *
 * install.sh informa de su avance escribiendo líneas en el archivo cuya ruta
 * recibe en la variable de entorno ARCRIS_PROGRESS_FILE:
 *
 *   STEPS|título 1|título 2|...   lista completa de pasos
 *   STEP|n                        empieza el paso n (1 = el primero)
 *   DONE                          todos los pasos han terminado
 *
 * Si el script no escribe nada (uno que no conozca el protocolo), la barra
 * se queda en modo de actividad y la lista vacía, como antes.
 *
 * El botón «Pausar» detiene la instalación (todos los procesos del script)
 * para poder leer el registro con calma, y «Reanudar» la continúa donde
 * estaba. Cómo se hace está en process_tree.h.
 */

// Estructura para datos de la página 8
typedef struct _Page8Data {
    AdwCarousel *carousel;
    GtkRevealer *revealer;

    // Widget principal de la página
    GtkWidget *main_content;

    // Cabecera
    GtkLabel *install_title;
    GtkLabel *step_label;
    GtkProgressBar *progress_bar;

    // Lista de pasos / registro detallado
    GtkStack *main_stack;
    GtkScrolledWindow *steps_scroll;
    GtkListBox *steps_list;
    VteTerminal *vte_terminal;

    // Pie
    GtkLabel *carousel_info;
    GtkToggleButton *terminal_button;
    AdwButtonContent *terminal_button_content;
    GtkButton *pause_button;
    AdwButtonContent *pause_button_content;

    // Pasos anunciados por el script
    GPtrArray *step_titles;   // gchar*: títulos en español (clave de traducción)
    GPtrArray *step_rows;     // AdwActionRow* de cada paso (no se poseen)
    gint current_step;        // 1 = primero; 0 = aún ninguno
    gboolean steps_done;      // el script anunció DONE

    // Archivo de progreso que escribe el script
    gchar *progress_path;
    guint progress_lines_read;

    // Timer que lee el progreso (y mueve la barra mientras no hay pasos)
    guint progress_bar_timeout_id;

    // Animación continua de la barra
    guint bar_tick_id;          // callback por fotograma
    gint64 last_frame;          // instante del fotograma anterior
    double shown_fraction;      // fracción que se está mostrando
    gint64 step_started;        // cuándo empezó el paso en curso
    double avg_step_seconds;    // duración media de los pasos ya terminados
    guint steps_timed;

    // Estado de la página
    gboolean is_installing;
    gboolean terminal_visible;

    // Pausa
    GPid child_pid;             // proceso que lanzó la terminal (0 = ninguno)
    gboolean paused;
    gint64 paused_at;           // cuándo se pausó, para no contarlo como avance
    guint resume_timeout_id;    // repite la reanudación hasta que todo marcha
    guint resume_passes;
    guint resume_clean_passes;

} Page8Data;

// Funciones principales de la página 8
void page8_init(GtkBuilder *builder, AdwCarousel *carousel, GtkRevealer *revealer);
void page8_cleanup(Page8Data *data);

// Funciones de configuración
void page8_setup_widgets(Page8Data *data);
void page8_load_data(Page8Data *data);

// Funciones de instalación
void page8_start_installation(Page8Data *data);
void page8_stop_installation(Page8Data *data);
void page8_execute_install_script(Page8Data *data);

// Funciones de terminal
void page8_setup_terminal(Page8Data *data);
void page8_show_terminal(Page8Data *data);
void page8_show_steps(Page8Data *data);
void page8_terminal_output(Page8Data *data, const gchar *text);

// Callbacks
void on_terminal_button_toggled(GtkToggleButton *button, gpointer user_data);

// Función de actualización de idioma
void page8_update_language(void);

// Funciones de estado
void page8_on_page_shown(void);
void page8_on_page_hidden(void);
GtkWidget* page8_get_widget(void);

// Funciones de navegación
gboolean page8_is_final_page(void);

// Función para obtener datos globales de page8
Page8Data* page8_get_data(void);

#endif /* PAGE8_H */
