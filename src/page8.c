#include "page8.h"
#include "page9.h"
#include "page10.h"
#include "config.h"
#include "variables_utils.h"
#include "i18n.h"
#include "process_tree.h"
#include <glib/gstdio.h>
#include <vte/vte.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

// Instancia global
static Page8Data *g_page8_data = NULL;

// Cada cuánto se lee el archivo de progreso (ms)
#define PROGRESS_POLL_INTERVAL 150

// Animación de la barra. Dentro de un paso no se sabe cuánto falta, así que la
// barra avanza sola hacia el final del paso, cada vez más despacio y sin
// llegar a él: nunca marca más de lo que el script ha confirmado.
#define STEP_CREEP_LIMIT      0.9    // parte del tramo del paso que puede recorrer sola
#define STEP_DEFAULT_SECONDS  30.0   // duración supuesta hasta medir algún paso
#define BAR_CATCH_UP_SPEED    5.0    // rapidez con que alcanza un salto (1/s)

// Forward declarations
static gboolean page8_navigate_to_completion(Page8Data *data);
static void on_install_script_finished(VteTerminal *terminal, gint status, gpointer user_data);
static void page8_update_step_label(Page8Data *data);
static void page8_stop_bar_animation(Page8Data *data);
static void page8_update_pause_button(Page8Data *data);
static void page8_forget_child(Page8Data *data);
static void on_pause_button_clicked(GtkButton *button, gpointer user_data);


Page8Data* page8_new(void)
{
    if (g_page8_data) {
        return g_page8_data;
    }

    Page8Data *data = g_new0(Page8Data, 1);
    data->step_titles = g_ptr_array_new_with_free_func(g_free);
    data->step_rows = g_ptr_array_new();

    g_page8_data = data;
    return data;
}

void page8_init(GtkBuilder *builder, AdwCarousel *carousel, GtkRevealer *revealer)
{
    (void)builder;

    if (g_page8_data) {
        LOG_INFO("Page8 ya está inicializada");
        return;
    }

    // Crear builder específico para la página 8
    GtkBuilder *page_builder = gtk_builder_new();
    GError *error = NULL;

    if (!gtk_builder_add_from_resource(page_builder, "/org/gtk/arcris/page8.ui", &error)) {
        LOG_ERROR("Error cargando page8.ui: %s", error ? error->message : "Unknown error");
        if (error) g_error_free(error);
        g_object_unref(page_builder);
        return;
    }

    Page8Data *data = page8_new();
    data->carousel = carousel;
    data->revealer = revealer;

#define OBJ(name) gtk_builder_get_object(page_builder, name)
    data->main_content   = GTK_WIDGET(OBJ("main_bin"));
    data->install_title  = GTK_LABEL(OBJ("install_title"));
    data->step_label     = GTK_LABEL(OBJ("step_label"));
    data->progress_bar   = GTK_PROGRESS_BAR(OBJ("progress_bar"));
    data->main_stack     = GTK_STACK(OBJ("main_stack"));
    data->steps_scroll   = GTK_SCROLLED_WINDOW(OBJ("steps_scroll"));
    data->steps_list     = GTK_LIST_BOX(OBJ("steps_list"));
    data->vte_terminal   = VTE_TERMINAL(OBJ("vte_terminal"));
    data->carousel_info  = GTK_LABEL(OBJ("carousel_info"));
    data->terminal_button = GTK_TOGGLE_BUTTON(OBJ("terminal_button"));
    data->terminal_button_content = ADW_BUTTON_CONTENT(OBJ("terminal_button_content"));
    data->pause_button = GTK_BUTTON(OBJ("pause_button"));
    data->pause_button_content = ADW_BUTTON_CONTENT(OBJ("pause_button_content"));
#undef OBJ

    if (!data->main_content || !data->main_stack || !data->terminal_button ||
        !data->install_title || !data->step_label || !data->progress_bar ||
        !data->steps_list || !data->vte_terminal) {
        LOG_ERROR("No se pudieron obtener todos los widgets necesarios de page8.ui");
        g_object_unref(page_builder);
        return;
    }

    // Agregar la página al carousel principal
    adw_carousel_append(carousel, data->main_content);

    page8_setup_widgets(data);
    page8_setup_terminal(data);

    g_signal_connect(data->terminal_button, "toggled",
                     G_CALLBACK(on_terminal_button_toggled), data);
    if (data->pause_button)
        g_signal_connect(data->pause_button, "clicked",
                         G_CALLBACK(on_pause_button_clicked), data);

    g_object_unref(page_builder);
    page8_update_language();
    LOG_INFO("Página 8 inicializada correctamente");
}

/* Borra el archivo de progreso y olvida su ruta. */
static void page8_discard_progress_file(Page8Data *data)
{
    if (!data->progress_path) return;
    g_unlink(data->progress_path);
    g_clear_pointer(&data->progress_path, g_free);
}

void page8_cleanup(Page8Data *data)
{
    if (!data) return;

    LOG_INFO("Limpiando página 8");

    // Detener instalación si está en progreso (para también el timer)
    page8_stop_installation(data);
    page8_stop_bar_animation(data);
    page8_discard_progress_file(data);

    g_clear_pointer(&data->step_titles, g_ptr_array_unref);
    g_clear_pointer(&data->step_rows, g_ptr_array_unref);

    g_free(data);
    g_page8_data = NULL;

    LOG_INFO("Página 8 limpiada");
}

void page8_setup_widgets(Page8Data *data)
{
    if (!data) return;

    gtk_progress_bar_set_pulse_step(data->progress_bar, 0.1);
    gtk_progress_bar_set_fraction(data->progress_bar, 0.0);
    gtk_stack_set_visible_child_name(data->main_stack, "steps_page");
}

void page8_load_data(Page8Data *data)
{
    (void)data;
}

/* ---- Lista de pasos ------------------------------------------------------ */

typedef enum {
    STEP_PENDING,
    STEP_RUNNING,
    STEP_DONE,
    STEP_FAILED
} StepState;

/* Cambia el indicador de una fila: punto, rueda girando, visto o error. */
static void step_row_set_state(GtkWidget *row, StepState state)
{
    GtkStack *indicator = g_object_get_data(G_OBJECT(row), "indicator");
    if (!indicator) return;

    static const char * const pages[] = { "pending", "running", "done", "failed" };
    gtk_stack_set_visible_child_name(indicator, pages[state]);

#if !ADW_CHECK_VERSION(1, 6, 0)
    // GtkSpinner hay que arrancarlo y pararlo a mano
    GtkSpinner *spinner = g_object_get_data(G_OBJECT(row), "spinner");
    if (spinner)
        gtk_spinner_set_spinning(spinner, state == STEP_RUNNING);
#endif

    // Los pasos que aún no han empezado se ven atenuados
    if (state == STEP_PENDING)
        gtk_widget_add_css_class(row, "dim-label");
    else
        gtk_widget_remove_css_class(row, "dim-label");
}

static GtkWidget *step_row_new(const gchar *title)
{
    GtkWidget *row = adw_action_row_new();
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), i18n_t(title));
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);

    GtkWidget *indicator = gtk_stack_new();
    gtk_widget_set_size_request(indicator, 20, 20);
    gtk_widget_set_valign(indicator, GTK_ALIGN_CENTER);

    GtkWidget *pending = gtk_label_new("•");
    gtk_stack_add_named(GTK_STACK(indicator), pending, "pending");

    // AdwSpinner se anima solo siempre que está a la vista, también después
    // de ocultar y volver a mostrar la lista (GtkSpinner se quedaba parado).
#if ADW_CHECK_VERSION(1, 6, 0)
    GtkWidget *spinner = adw_spinner_new();
#else
    GtkWidget *spinner = gtk_spinner_new();
#endif
    gtk_stack_add_named(GTK_STACK(indicator), spinner, "running");

    GtkWidget *done = gtk_image_new_from_icon_name("object-select-symbolic");
    gtk_widget_add_css_class(done, "success");
    gtk_stack_add_named(GTK_STACK(indicator), done, "done");

    GtkWidget *failed = gtk_image_new_from_icon_name("dialog-error-symbolic");
    gtk_widget_add_css_class(failed, "error");
    gtk_stack_add_named(GTK_STACK(indicator), failed, "failed");

    adw_action_row_add_prefix(ADW_ACTION_ROW(row), indicator);
    g_object_set_data(G_OBJECT(row), "indicator", indicator);
    g_object_set_data(G_OBJECT(row), "spinner", spinner);

    step_row_set_state(row, STEP_PENDING);
    return row;
}

/* Vacía la lista y el estado de pasos (antes de cada instalación). */
static void page8_reset_steps(Page8Data *data)
{
    gtk_list_box_remove_all(data->steps_list);
    g_ptr_array_set_size(data->step_rows, 0);
    g_ptr_array_set_size(data->step_titles, 0);
    data->current_step = 0;
    data->steps_done = FALSE;
    data->progress_lines_read = 0;
    data->shown_fraction = 0.0;
    data->avg_step_seconds = 0.0;
    data->steps_timed = 0;
    data->step_started = g_get_monotonic_time();

    gtk_progress_bar_set_fraction(data->progress_bar, 0.0);
    page8_update_step_label(data);
}

/* Porcentaje completado junto a la barra: "30%". Mientras el script no
 * anuncia sus pasos no hay porcentaje que mostrar. */
static void page8_update_step_label(Page8Data *data)
{
    guint total = data->step_titles->len;

    if (total == 0) {
        gtk_label_set_text(data->step_label, "");
        return;
    }

    // Hacia abajo: no se enseña un porcentaje aún no alcanzado
    gchar *text = g_strdup_printf("%d%%", (int)(data->shown_fraction * 100.0 + 0.001));
    if (g_strcmp0(gtk_label_get_text(data->step_label), text) != 0)
        gtk_label_set_text(data->step_label, text);
    g_free(text);
}

/* Fracción a la que debe tender la barra en este instante. */
static double page8_target_fraction(Page8Data *data, gint64 now)
{
    guint total = data->step_rows->len;
    if (total == 0) return 0.0;
    if (data->steps_done) return 1.0;
    if (data->current_step < 1) return 0.0;

    double base = (double)(data->current_step - 1) / total;
    double span = 1.0 / total;
    double elapsed = (now - data->step_started) / (double)G_USEC_PER_SEC;
    double typical = data->avg_step_seconds > 0 ? data->avg_step_seconds : STEP_DEFAULT_SECONDS;

    // Avance propio dentro del paso: rápido al principio y frenando después
    // (curva que tiende a 1 sin alcanzarlo; no necesita la biblioteca matemática)
    double x = 2.0 * elapsed / typical;
    return base + span * STEP_CREEP_LIMIT * (x / (1.0 + x));
}

/* Un fotograma de la animación de la barra. */
static gboolean page8_bar_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
    Page8Data *data = page8_get_data();
    if (!data || data != user_data) return G_SOURCE_REMOVE;

    gint64 now = gdk_frame_clock_get_frame_time(clock);
    double dt = data->last_frame > 0 ? (now - data->last_frame) / (double)G_USEC_PER_SEC : 0.0;
    data->last_frame = now;

    // Sin pasos anunciados la barra está en modo de actividad: no tocarla
    if (data->step_rows->len == 0) return G_SOURCE_CONTINUE;

    double target = page8_target_fraction(data, now);
    double delta = target - data->shown_fraction;
    if (delta > 0)
        data->shown_fraction += delta * MIN(1.0, dt * BAR_CATCH_UP_SPEED);
    if (target - data->shown_fraction < 0.0005)
        data->shown_fraction = MAX(data->shown_fraction, target);

    gtk_progress_bar_set_fraction(data->progress_bar, data->shown_fraction);
    page8_update_step_label(data);

    // Terminada la instalación y con la barra llena, la animación sobra
    if (data->steps_done && data->shown_fraction >= 1.0) {
        data->bar_tick_id = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void page8_start_bar_animation(Page8Data *data)
{
    if (data->bar_tick_id != 0) return;
    data->last_frame = 0;
    data->bar_tick_id = gtk_widget_add_tick_callback(GTK_WIDGET(data->progress_bar),
                                                     page8_bar_tick, data, NULL);
}

static void page8_stop_bar_animation(Page8Data *data)
{
    if (data->bar_tick_id == 0) return;
    gtk_widget_remove_tick_callback(GTK_WIDGET(data->progress_bar), data->bar_tick_id);
    data->bar_tick_id = 0;
}

/* Desplaza la lista lo justo para que se vea el paso en curso. */
static gboolean page8_scroll_to_current_step(gpointer user_data)
{
    Page8Data *data = page8_get_data();
    if (!data || data != user_data || !data->steps_scroll) return G_SOURCE_REMOVE;
    if (data->current_step < 1 || (guint)data->current_step > data->step_rows->len)
        return G_SOURCE_REMOVE;

    GtkWidget *row = g_ptr_array_index(data->step_rows, data->current_step - 1);
    graphene_rect_t bounds;
    if (!gtk_widget_compute_bounds(row, GTK_WIDGET(data->steps_list), &bounds))
        return G_SOURCE_REMOVE;

    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(data->steps_scroll);
    double value = gtk_adjustment_get_value(adj);
    double page = gtk_adjustment_get_page_size(adj);
    double top = bounds.origin.y, bottom = bounds.origin.y + bounds.size.height;

    // Dejar a la vista también el paso siguiente, si cabe
    double margin = bounds.size.height;
    if (top < value)
        gtk_adjustment_set_value(adj, top);
    else if (bottom + margin > value + page)
        gtk_adjustment_set_value(adj, bottom + margin - page);

    return G_SOURCE_REMOVE;
}

/* El script anunció su lista de pasos. */
static void page8_set_steps(Page8Data *data, gchar **titles)
{
    page8_reset_steps(data);

    for (gchar **title = titles; *title; title++) {
        if (!**title) continue;
        GtkWidget *row = step_row_new(*title);
        gtk_list_box_append(data->steps_list, row);
        g_ptr_array_add(data->step_rows, row);
        g_ptr_array_add(data->step_titles, g_strdup(*title));
    }
    LOG_INFO("Instalación: %u pasos anunciados", data->step_rows->len);
}

/* Empieza el paso `step` (1 = primero): los anteriores quedan terminados. */
static void page8_set_current_step(Page8Data *data, gint step)
{
    guint total = data->step_rows->len;
    if (total == 0 || step < 1) return;
    if ((guint)step > total) step = (gint)total;

    // Lo que duró el paso anterior afina la velocidad de la barra en este
    gint64 now = g_get_monotonic_time();
    if (data->current_step >= 1 && step > data->current_step) {
        double seconds = (now - data->step_started) / (double)G_USEC_PER_SEC;
        data->avg_step_seconds = (data->avg_step_seconds * data->steps_timed + seconds)
                                 / (data->steps_timed + 1);
        data->steps_timed++;
    }
    data->step_started = now;

    data->current_step = step;
    for (guint i = 0; i < total; i++) {
        GtkWidget *row = g_ptr_array_index(data->step_rows, i);
        step_row_set_state(row, (gint)i + 1 < step ? STEP_DONE
                              : (gint)i + 1 == step ? STEP_RUNNING : STEP_PENDING);
    }

    // La barra la mueve page8_bar_tick, de forma continua
    g_idle_add(page8_scroll_to_current_step, data);
}

/* Todos los pasos terminados. */
static void page8_set_all_done(Page8Data *data)
{
    data->steps_done = TRUE;
    for (guint i = 0; i < data->step_rows->len; i++)
        step_row_set_state(g_ptr_array_index(data->step_rows, i), STEP_DONE);

    // page8_bar_tick lleva la barra hasta el 100 %; si ya no hay animación
    // (o no llegó a haber pasos), se completa aquí directamente.
    if (data->bar_tick_id == 0 || data->step_rows->len == 0) {
        data->shown_fraction = 1.0;
        gtk_progress_bar_set_fraction(data->progress_bar, 1.0);
        page8_update_step_label(data);
    }
}

/* El script falló: se marca el paso en el que estaba. */
static void page8_mark_current_step_failed(Page8Data *data)
{
    if (data->steps_done || data->current_step < 1 ||
        (guint)data->current_step > data->step_rows->len)
        return;
    step_row_set_state(g_ptr_array_index(data->step_rows, data->current_step - 1), STEP_FAILED);
}

/* Lee del archivo de progreso las líneas nuevas y las aplica. */
static void page8_read_progress(Page8Data *data)
{
    if (!data->progress_path) return;

    gchar *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(data->progress_path, &contents, &length, NULL))
        return;

    // Una línea a medio escribir (sin salto final) se deja para la próxima
    gchar *last_newline = length > 0 ? strrchr(contents, '\n') : NULL;
    if (!last_newline) {
        g_free(contents);
        return;
    }
    *last_newline = '\0';

    gchar **lines = g_strsplit(contents, "\n", -1);
    guint n_lines = g_strv_length(lines);

    for (guint i = data->progress_lines_read; i < n_lines; i++) {
        const gchar *line = lines[i];

        if (g_str_has_prefix(line, "STEPS|")) {
            gchar **titles = g_strsplit(line + strlen("STEPS|"), "|", -1);
            page8_set_steps(data, titles);
            g_strfreev(titles);
        } else if (g_str_has_prefix(line, "STEP|")) {
            page8_set_current_step(data, atoi(line + strlen("STEP|")));
        } else if (g_strcmp0(line, "DONE") == 0) {
            page8_set_all_done(data);
        }
    }
    data->progress_lines_read = n_lines;

    g_strfreev(lines);
    g_free(contents);
}

/* Timer de la instalación: lee el progreso y, mientras el script no haya
 * anunciado sus pasos, mantiene la barra en modo de actividad. */
static gboolean page8_progress_tick(gpointer user_data)
{
    Page8Data *data = (Page8Data*)user_data;
    if (!data || !data->progress_bar) return G_SOURCE_REMOVE;

    page8_read_progress(data);

    if (data->step_rows->len == 0 && !data->paused)
        gtk_progress_bar_pulse(data->progress_bar);

    return G_SOURCE_CONTINUE;
}

static void page8_start_progress_timer(Page8Data *data)
{
    if (data->progress_bar_timeout_id != 0) return;
    data->progress_bar_timeout_id = g_timeout_add(PROGRESS_POLL_INTERVAL,
                                                  page8_progress_tick, data);
}

static void page8_stop_progress_timer(Page8Data *data)
{
    if (data->progress_bar_timeout_id == 0) return;
    g_source_remove(data->progress_bar_timeout_id);
    data->progress_bar_timeout_id = 0;
}

/* ---- Pausa ---------------------------------------------------------------- */

/* Texto e icono del botón de pausa, y aviso bajo el título, según el estado */
static void page8_update_pause_button(Page8Data *data)
{
    if (data->pause_button_content) {
        adw_button_content_set_label(data->pause_button_content,
            data->paused ? i18n_t("Reanudar") : i18n_t("Pausar"));
        adw_button_content_set_icon_name(data->pause_button_content,
            data->paused ? "media-playback-start-symbolic" : "media-playback-pause-symbolic");
    }
    if (data->pause_button) {
        gtk_widget_set_sensitive(GTK_WIDGET(data->pause_button),
                                 data->is_installing && data->child_pid > 0);
        // «Reanudar» resaltado: es lo que hay que pulsar para seguir
        if (data->paused)
            gtk_widget_add_css_class(GTK_WIDGET(data->pause_button), "suggested-action");
        else
            gtk_widget_remove_css_class(GTK_WIDGET(data->pause_button), "suggested-action");
    }
    if (data->carousel_info)
        gtk_label_set_text(data->carousel_info, data->paused
            ? i18n_t("Instalación en pausa. Pulse «Reanudar» para continuar.")
            : i18n_t("Esto puede demorar varios minutos, dependiendo de su conexión a Internet, por favor, espere..."));
}

static void page8_stop_resume_timer(Page8Data *data)
{
    if (data->resume_timeout_id == 0) return;
    g_source_remove(data->resume_timeout_id);
    data->resume_timeout_id = 0;
}

/*
 * Reanudar no es instantáneo: «sudo» y «script», al despertar, ven que su
 * proceso hijo estuvo detenido y se detienen ellos mismos una vez más (hacen
 * lo que haría una shell con Ctrl+Z). Se repite la orden cada cuarto de
 * segundo hasta que varias pasadas seguidas no encuentran nada detenido.
 */
#define RESUME_INTERVAL_MS   250
#define RESUME_CLEAN_PASSES  4      // pasadas seguidas sin nada detenido
#define RESUME_MAX_PASSES    60     // 15 segundos como mucho

static gboolean page8_resume_tick(gpointer user_data)
{
    Page8Data *data = page8_get_data();
    if (!data || data != user_data) return G_SOURCE_REMOVE;

    if (data->child_pid <= 0 || data->paused) {
        data->resume_timeout_id = 0;
        return G_SOURCE_REMOVE;
    }

    if (process_tree_resume(data->child_pid) == 0)
        data->resume_clean_passes++;
    else
        data->resume_clean_passes = 0;
    data->resume_passes++;

    if (data->resume_clean_passes >= RESUME_CLEAN_PASSES ||
        data->resume_passes >= RESUME_MAX_PASSES) {
        data->resume_timeout_id = 0;
        return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}

static void page8_pause(Page8Data *data)
{
    if (data->paused || data->child_pid <= 0) return;

    // Una reanudación a medias volvería a poner en marcha lo que se detenga
    page8_stop_resume_timer(data);

    GError *error = NULL;
    if (!process_tree_pause(data->child_pid, &error)) {
        LOG_ERROR("No se pudo pausar la instalación: %s",
                  error ? error->message : "error desconocido");
        g_clear_error(&error);
        // Que no quede a medias: lo que sí se detuvo, se reanuda
        data->resume_passes = 0;
        data->resume_clean_passes = 0;
        data->resume_timeout_id = g_timeout_add(RESUME_INTERVAL_MS, page8_resume_tick, data);
        if (data->carousel_info)
            gtk_label_set_text(data->carousel_info, i18n_t("No se pudo pausar la instalación"));
        return;
    }

    data->paused = TRUE;
    data->paused_at = g_get_monotonic_time();
    page8_stop_bar_animation(data);     // la barra se queda quieta
    page8_update_pause_button(data);
    LOG_INFO("Instalación en pausa");
}

static void page8_resume(Page8Data *data)
{
    if (!data->paused) return;

    data->paused = FALSE;
    // El tiempo en pausa no cuenta como duración del paso en curso
    if (data->paused_at > 0 && data->step_started > 0)
        data->step_started += g_get_monotonic_time() - data->paused_at;
    data->paused_at = 0;

    if (data->child_pid > 0) {
        process_tree_resume(data->child_pid);
        data->resume_passes = 0;
        data->resume_clean_passes = 0;
        page8_stop_resume_timer(data);
        data->resume_timeout_id = g_timeout_add(RESUME_INTERVAL_MS, page8_resume_tick, data);
    }

    if (data->is_installing)
        page8_start_bar_animation(data);
    page8_update_pause_button(data);
    LOG_INFO("Instalación reanudada");
}

/*
 * La instalación terminó o se está cerrando el programa: el proceso deja de
 * ser nuestro. Si estaba en pausa se reanuda antes, sin esperar a ningún
 * temporizador: al cerrar la ventana no puede quedar nada detenido para siempre.
 */
static void page8_forget_child(Page8Data *data)
{
    page8_stop_resume_timer(data);

    if (data->paused && data->child_pid > 0) {
        guint clean = 0;
        for (guint pass = 0; pass < RESUME_MAX_PASSES && clean < RESUME_CLEAN_PASSES; pass++) {
            if (process_tree_resume(data->child_pid) == 0) clean++; else clean = 0;
            g_usleep(100 * 1000);
        }
    }

    data->paused = FALSE;
    data->paused_at = 0;
    data->child_pid = 0;
    page8_update_pause_button(data);
}

static void on_pause_button_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    Page8Data *data = (Page8Data*)user_data;
    if (!data) return;

    if (data->paused)
        page8_resume(data);
    else
        page8_pause(data);
}

/* ---- Instalación --------------------------------------------------------- */

void page8_start_installation(Page8Data *data)
{
    if (!data) return;

    LOG_INFO("Iniciando proceso de instalación");

    data->is_installing = TRUE;
    page8_reset_steps(data);

    // Archivo donde el script irá anotando su avance
    page8_discard_progress_file(data);
    //
    // No puede estar en /tmp. El programa lo crea con el usuario que lo lanza
    // y el script escribe en él como root (install.sh se relanza con sudo).
    // En /tmp eso falla con «Permission denied» incluso para root: el kernel
    // (fs.protected_regular) no deja abrir para escribir, en una carpeta
    // pública como /tmp, un archivo que es de otro usuario. La carpeta de
    // ejecución del usuario (/run/user/UID) es solo suya y no tiene esa
    // restricción; si no existe, GLib da ~/.cache, que tampoco la tiene.
    const gchar *progress_dir = g_get_user_runtime_dir();
    g_mkdir_with_parents(progress_dir, 0700);
    data->progress_path = g_strdup_printf("%s/arcris-progress-%d.txt",
                                          progress_dir, (int)getpid());
    if (!g_file_set_contents(data->progress_path, "", 0, NULL))
        LOG_WARNING("No se pudo crear el archivo de progreso %s", data->progress_path);

    page8_start_progress_timer(data);
    page8_start_bar_animation(data);

    // Ejecutar script de instalación en la terminal VTE
    page8_execute_install_script(data);
}

void page8_stop_installation(Page8Data *data)
{
    if (!data) return;

    data->is_installing = FALSE;
    page8_forget_child(data);
    page8_stop_progress_timer(data);
}

/* ---- Terminal (registro detallado) --------------------------------------- */

void page8_setup_terminal(Page8Data *data)
{
    if (!data || !data->vte_terminal) return;

    // Líneas que se pueden volver a ver subiendo: suficientes para repasar
    // con la instalación en pausa lo que acaba de pasar
    vte_terminal_set_scrollback_lines(data->vte_terminal, 10000);
    vte_terminal_set_scroll_on_output(data->vte_terminal, TRUE);
    vte_terminal_set_scroll_on_keystroke(data->vte_terminal, TRUE);
    vte_terminal_set_audible_bell(data->vte_terminal, FALSE);

    // Configurar colores del terminal (tema oscuro)
    GdkRGBA fg_color, bg_color;
    gdk_rgba_parse(&fg_color, "#FFFFFF");
    gdk_rgba_parse(&bg_color, "#1E1E1E");
    vte_terminal_set_colors(data->vte_terminal, &fg_color, &bg_color, NULL, 0);

    // Configurar fuente
    PangoFontDescription *font_desc = pango_font_description_from_string("Monospace 11");
    vte_terminal_set_font(data->vte_terminal, font_desc);
    pango_font_description_free(font_desc);

    page8_terminal_output(data, "=== Terminal de Instalación de Arcris Linux ===\r\n");
    page8_terminal_output(data, "Preparando instalación del sistema...\r\n\r\n");
}

/* Texto del botón según lo que se esté viendo */
static void page8_update_terminal_button(Page8Data *data)
{
    if (!data->terminal_button_content) return;
    adw_button_content_set_label(data->terminal_button_content,
        data->terminal_visible ? i18n_t("Ver lista de pasos")
                               : i18n_t("Ver registro detallado"));
    adw_button_content_set_icon_name(data->terminal_button_content,
        data->terminal_visible ? "view-list-symbolic" : "utilities-terminal-symbolic");
}

void page8_show_terminal(Page8Data *data)
{
    if (!data || !data->main_stack) return;

    gtk_stack_set_visible_child_name(data->main_stack, "terminal_page");
    data->terminal_visible = TRUE;
    page8_update_terminal_button(data);
}

void page8_show_steps(Page8Data *data)
{
    if (!data || !data->main_stack) return;

    gtk_stack_set_visible_child_name(data->main_stack, "steps_page");
    data->terminal_visible = FALSE;
    page8_update_terminal_button(data);
    g_idle_add(page8_scroll_to_current_step, data);
}

void page8_terminal_output(Page8Data *data, const gchar *text)
{
    if (!data || !data->vte_terminal || !text) return;

    // Escribir texto en la terminal
    vte_terminal_feed(data->vte_terminal, text, -1);
}

// La instalación no pudo arrancar o terminó con error: parar animaciones y
// llevar al usuario a la página de error.
static void page8_handle_install_failure(Page8Data *data)
{
    if (!data) return;

    // Una última lectura por si el script alcanzó a anotar algo más
    page8_read_progress(data);
    page8_stop_installation(data);
    page8_stop_bar_animation(data);
    page8_mark_current_step_failed(data);

    GtkWidget *page10_widget = page10_get_widget();
    if (page10_widget && data->carousel)
        adw_carousel_scroll_to(data->carousel, page10_widget, TRUE);
}

// Resultado del lanzamiento del script. Si falla (p. ej. falta
// /usr/bin/script) nunca llegará "child-exited", así que hay que tratarlo aquí
// o la interfaz se quedaría esperando para siempre.
static void on_install_script_spawned(VteTerminal *terminal, GPid pid,
                                      GError *error, gpointer user_data)
{
    (void)terminal;

    if (!error) {
        LOG_INFO("Script de instalación lanzado en VTE (pid %d)", (int)pid);
        // Con el proceso en marcha ya se puede pausar
        Page8Data *running = page8_get_data();
        if (running && running == user_data && running->is_installing) {
            running->child_pid = pid;
            page8_update_pause_button(running);
        }
        return;
    }

    LOG_ERROR("Error ejecutando script de instalación: %s", error->message);

    // user_data solo se usa si la página sigue viva
    Page8Data *data = page8_get_data();
    if (!data || data != user_data) return;

    g_signal_handlers_disconnect_by_func(data->vte_terminal,
                                         on_install_script_finished, data);
    page8_terminal_output(data, "ERROR: No se pudo ejecutar el script de instalación\r\n");
    page8_handle_install_failure(data);
}

// Callback para cuando el script de instalación termine
static void on_install_script_finished(VteTerminal *terminal, gint status, gpointer user_data)
{
    Page8Data *data = (Page8Data*)user_data;

    // La instalación ha terminado, bien o mal: leer lo último que anotó el
    // script y parar el timer, que seguiría despertando el bucle principal
    // durante toda la página final.
    page8_read_progress(data);
    page8_stop_installation(data);

    LOG_INFO("=== DEBUG: CALLBACK on_install_script_finished EJECUTADO ===");
    LOG_INFO("DEBUG: terminal=%p, status=%d, user_data=%p", terminal, status, user_data);
    LOG_INFO("DEBUG: data=%p", data);
    LOG_INFO("Script de instalación terminado con estado: %d", status);

    if (status == 0) {
        page8_set_all_done(data);
        LOG_INFO("=== DEBUG: Script terminado exitosamente ===");
        LOG_INFO("Instalación completada exitosamente - navegando a página 9");
        LOG_INFO("DEBUG: Programando timeout de 1 segundo para navegación...");

        // Dar un pequeño delay para que el usuario vea el mensaje final
        guint timeout_id = g_timeout_add(1000, (GSourceFunc)page8_navigate_to_completion, data);
        LOG_INFO("DEBUG: Timeout programado con ID: %u", timeout_id);
    } else {
        LOG_ERROR("Script de instalación falló con código: %d", status);
        page8_handle_install_failure(data);
    }

    // Desconectar la señal para evitar múltiples llamadas
    g_signal_handlers_disconnect_by_func(terminal, on_install_script_finished, user_data);
}

// Función para navegar a la página de finalización
static gboolean page8_navigate_to_completion(Page8Data *data)
{
    if (!data || !data->carousel) {
        LOG_ERROR("DEBUG: page8_navigate_to_completion - data o carousel es NULL");
        LOG_ERROR("DEBUG: data=%p, carousel=%p", data, data ? data->carousel : NULL);
        return FALSE;
    }

    LOG_INFO("=== DEBUG: Navegando a página de finalización (page9) ===");

    // Navegar a la página 9 (debería ser la última - ya inicializada en carousel)
    guint total_pages = adw_carousel_get_n_pages(data->carousel);
    LOG_INFO("DEBUG: Total de páginas en carousel: %u", total_pages);

    if (total_pages == 0) {
        LOG_ERROR("DEBUG: Carousel no tiene páginas!");
        return FALSE;
    }

    guint page9_index = total_pages - 2; // page9 es la penúltima (page10/error es la última)
    LOG_INFO("DEBUG: Calculado page9_index = %u (penúltima página, page10/error es la última)", page9_index);

    // Listar todas las páginas para debugging
    for (guint i = 0; i < total_pages; i++) {
        GtkWidget *widget = adw_carousel_get_nth_page(data->carousel, i);
        LOG_INFO("DEBUG: Página %u: widget=%p", i, widget);
    }

    GtkWidget *page9_widget = adw_carousel_get_nth_page(data->carousel, page9_index);
    LOG_INFO("DEBUG: page9_widget obtenido = %p", page9_widget);

    if (page9_widget) {
        LOG_INFO("DEBUG: Ejecutando adw_carousel_scroll_to...");
        adw_carousel_scroll_to(data->carousel, page9_widget, TRUE);
        LOG_INFO("Navegación a página 9 completada exitosamente");

        // Verificar que realmente cambió
        guint current_page = (guint)adw_carousel_get_position(data->carousel);
        LOG_INFO("DEBUG: Página actual después de scroll_to: %u", current_page);
    } else {
        LOG_ERROR("DEBUG: No se pudo encontrar la página 9 en el carousel");
        LOG_ERROR("DEBUG: page9_index=%u, total_pages=%u", page9_index, total_pages);
    }

    return FALSE; // No repetir el timeout
}

void page8_execute_install_script(Page8Data *data)
{
    if (!data || !data->vte_terminal) return;

    LOG_INFO("Ejecutando script de instalación en terminal VTE");

    // Ruta al script de instalación
    gchar *current_dir = g_get_current_dir();
    gchar *script_path = g_build_filename(current_dir, "data", "bash", "install.sh", NULL);
    g_free(current_dir);

    LOG_INFO("Ruta del script: %s", script_path);

    // Verificar que el script existe
    if (!g_file_test(script_path, G_FILE_TEST_EXISTS)) {
        LOG_ERROR("Script de instalación no encontrado: %s", script_path);
        page8_terminal_output(data, "ERROR: Script de instalación no encontrado\r\n");
        g_free(script_path);
        page8_handle_install_failure(data);
        return;
    }

    // Volcar a disco la configuración elegida. Durante toda la sesión vive
    // en memoria; este es el momento en que install.sh va a leerla.
    GError *flush_error = NULL;
    if (!vars_flush(&flush_error)) {
        LOG_ERROR("No se pudo escribir variables.sh: %s",
                  flush_error ? flush_error->message : "error desconocido");
        g_clear_error(&flush_error);
        page8_terminal_output(data, "ERROR: No se pudo guardar la configuración (variables.sh)\r\n");
        g_free(script_path);
        page8_handle_install_failure(data);
        return;
    }

    // Hacer el script ejecutable (sin lanzar una shell)
    if (g_chmod(script_path, 0755) != 0) {
        LOG_WARNING("No se pudo hacer ejecutable el script");
    }

    // Preparar argumentos para ejecutar el script
    // --return: propagar el exit code del comando interno
    // La ruta va entrecomillada: un directorio con espacios rompía "bash %s".
    gchar *quoted_script = g_shell_quote(script_path);
    gchar *inner_command = g_strdup_printf("bash %s", quoted_script);
    gchar *log_path = g_build_filename(g_get_home_dir(), "install.log", NULL);
    g_free(quoted_script);

    gchar *argv[] = {
        "/usr/bin/script",
        "--return",
        "-q",
        "-c",
        inner_command,
        log_path,
        NULL
    };

    // Variables de entorno. ARCRIS_PROGRESS_FILE es el archivo donde el script
    // anota su avance; ARCRIS_STEP_SECONDS solo se pasa si está definida (la
    // usa el script de simulación para acortar los pasos en pruebas).
    gchar *progress_env = g_strdup_printf("ARCRIS_PROGRESS_FILE=%s",
                                          data->progress_path ? data->progress_path : "");
    const gchar *step_seconds = g_getenv("ARCRIS_STEP_SECONDS");
    gchar *step_env = step_seconds ? g_strdup_printf("ARCRIS_STEP_SECONDS=%s", step_seconds) : NULL;
    gchar *envp[] = {
        "TERM=xterm-256color",
        "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
        progress_env,
        step_env,   // NULL si no está definida: termina ahí la lista
        NULL
    };

    // Conectar señal para detectar cuando el proceso termine (una sola vez)
    g_signal_handlers_disconnect_by_func(data->vte_terminal,
                                         on_install_script_finished, data);
    g_signal_connect(data->vte_terminal, "child-exited",
                     G_CALLBACK(on_install_script_finished), data);

    // Ejecutar el script en la terminal VTE. El resultado del lanzamiento
    // llega por callback: vte_terminal_spawn_async no devuelve ningún error
    // de forma síncrona.
    vte_terminal_spawn_async(
        data->vte_terminal,
        VTE_PTY_DEFAULT,
        NULL,                    // working directory (usar actual)
        argv,                    // argumentos (VTE los copia)
        envp,                    // variables de entorno
        G_SPAWN_DEFAULT,         // flags
        NULL,                    // child setup function
        NULL,                    // child setup data
        NULL,                    // child setup data destroy
        -1,                      // timeout
        NULL,                    // cancellable
        on_install_script_spawned,
        data
    );

    page8_terminal_output(data, "Ejecutando script de instalación...\r\n");

    g_free(progress_env);
    g_free(step_env);
    g_free(inner_command);
    g_free(log_path);
    g_free(script_path);
}

void on_terminal_button_toggled(GtkToggleButton *button, gpointer user_data)
{
    Page8Data *data = (Page8Data*)user_data;
    if (!data) return;

    if (gtk_toggle_button_get_active(button))
        page8_show_terminal(data);
    else
        page8_show_steps(data);
}

void page8_on_page_shown(void)
{
    LOG_INFO("Página 8 mostrada");
}

void page8_on_page_hidden(void)
{
    LOG_INFO("Página 8 ocultada");
}

GtkWidget* page8_get_widget(void)
{
    if (g_page8_data && g_page8_data->main_content) {
        return g_page8_data->main_content;
    }
    return NULL;
}

gboolean page8_is_final_page(void)
{
    // Page8 es la página final de instalación
    return TRUE;
}

Page8Data* page8_get_data(void)
{
    return g_page8_data;
}

void page8_update_language(void)
{
    Page8Data *data = g_page8_data;
    if (!data) return;

    if (data->install_title)
        gtk_label_set_text(data->install_title, i18n_t("Instalando Arch Linux"));
    // Botón de pausa y aviso bajo el título (cambia si está en pausa)
    page8_update_pause_button(data);

    // Títulos de los pasos y paso actual
    for (guint i = 0; data->step_rows && i < data->step_rows->len; i++)
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g_ptr_array_index(data->step_rows, i)),
                                      i18n_t(g_ptr_array_index(data->step_titles, i)));
    if (data->step_label)
        page8_update_step_label(data);
    page8_update_terminal_button(data);
}
