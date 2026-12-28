#include "page1.h"
#include "page2.h"
#include "i18n.h"
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <gio/gio.h>
#include <glib/gstdio.h>

#include "commit.h"     // ARCRIS_COMMIT: el commit del que sale este programa

#define ARCRIS_REMOTE_URL  "https://github.com/CodigoCristo/ArcrisGUI.git"
// Guion de actualización, guardado dentro del programa (data/actualizar.sh)
#define ARCRIS_UPDATE_SCRIPT "/org/gtk/arcris/actualizar.sh"
// Carpeta de las versiones descargadas, dentro de ~/.local/share
#define ARCRIS_UPDATE_DIR  "arcris-actualizado"

static gboolean is_git_sha(const gchar *text);

// Variable global para datos de la página 1
static Page1Data *g_page1_data = NULL;

// ── Comprobación de conectividad (asíncrona) ────────────────────────────────
//
// Antes se usaba system("ping ...") / system("curl ...") en el hilo de la
// interfaz: sin red la ventana se congelaba hasta 9 segundos de cada 12.
// Ahora se intenta una conexión TCP asíncrona a varios destinos, en orden;
// basta con que uno responda. El último usa un nombre de dominio, así que
// también detecta un DNS que no resuelve.

typedef struct {
    const char *host;
    guint16 port;
} ConnectivityTarget;

static const ConnectivityTarget CONNECTIVITY_TARGETS[] = {
    { "1.1.1.1",       443 },   // Cloudflare
    { "8.8.8.8",       53  },   // Google DNS (TCP)
    { "archlinux.org", 443 },   // Requiere DNS funcional
};

#define CONNECTIVITY_TIMEOUT_SECONDS 3

static GCancellable *g_connectivity_cancellable = NULL;
static gboolean g_connectivity_check_running = FALSE;
static gboolean g_connectivity_force_ui = FALSE;

static void update_internet_ui(gboolean has_internet);
static void connectivity_try_target(guint index);

// Aplica el resultado de una comprobación (siempre en el hilo principal)
static void connectivity_apply_result(gboolean current_status)
{
    if (!g_page1_data) return;

    gboolean changed = (current_status != g_page1_data->has_internet);

    if (!changed && !g_connectivity_force_ui)
        return;

    if (changed) {
        gboolean now_connected = current_status;

        g_print("🔄 Cambio de estado de internet: %s -> %s\n",
                g_page1_data->has_internet ? "conectado" : "desconectado",
                current_status ? "conectado" : "desconectado");

        g_page1_data->has_internet = current_status;

        // Solo en la transición desconectado -> conectado de una sesión de
        // monitoreo ya en marcha (la primera comprobación no cuenta: page2
        // ya lanza su propia autoconfiguración al iniciar).
        if (now_connected && !g_connectivity_force_ui &&
            !g_page1_data->auto_configured) {
            g_print("🌐 Configurando automáticamente combo rows con datos de geolocalización...\n");
            auto_configure_combo_rows();
            g_page1_data->auto_configured = TRUE;
        }
    }

    g_connectivity_force_ui = FALSE;
    update_internet_ui(current_status);
}

static void on_connectivity_connect_done(GObject *source, GAsyncResult *result,
                                         gpointer user_data)
{
    GSocketClient *client = G_SOCKET_CLIENT(source);
    guint index = GPOINTER_TO_UINT(user_data);
    GError *error = NULL;

    GSocketConnection *connection =
        g_socket_client_connect_to_host_finish(client, result, &error);

    if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
        // Monitoreo detenido: no tocar ningún estado
        g_error_free(error);
        g_object_unref(client);
        return;
    }
    g_clear_error(&error);
    g_object_unref(client);

    if (connection) {
        g_io_stream_close(G_IO_STREAM(connection), NULL, NULL);
        g_object_unref(connection);
        g_connectivity_check_running = FALSE;
        connectivity_apply_result(TRUE);
        return;
    }

    if (index + 1 < G_N_ELEMENTS(CONNECTIVITY_TARGETS)) {
        connectivity_try_target(index + 1);
        return;
    }

    g_connectivity_check_running = FALSE;
    connectivity_apply_result(FALSE);
}

static void connectivity_try_target(guint index)
{
    GSocketClient *client = g_socket_client_new();
    g_socket_client_set_timeout(client, CONNECTIVITY_TIMEOUT_SECONDS);

    g_socket_client_connect_to_host_async(client,
                                          CONNECTIVITY_TARGETS[index].host,
                                          CONNECTIVITY_TARGETS[index].port,
                                          g_connectivity_cancellable,
                                          on_connectivity_connect_done,
                                          GUINT_TO_POINTER(index));
}

// Lanza una comprobación si no hay otra en curso
static void connectivity_start_check(void)
{
    if (g_connectivity_check_running) return;

    if (!g_connectivity_cancellable)
        g_connectivity_cancellable = g_cancellable_new();

    g_connectivity_check_running = TRUE;
    connectivity_try_target(0);
}

// Cancela cualquier comprobación pendiente
static void connectivity_cancel(void)
{
    if (g_connectivity_cancellable) {
        g_cancellable_cancel(g_connectivity_cancellable);
        g_clear_object(&g_connectivity_cancellable);
    }
    g_connectivity_check_running = FALSE;
    g_connectivity_force_ui = FALSE;
}

// Función para actualizar la UI según el estado de internet
// ¿Tiene sentido buscar una versión nueva?
//
// El instalador se actualiza a sí mismo: descarga el repositorio, lo compila y
// se reinicia desde la versión nueva (ver «Actualización», más abajo). Para eso
// hacen falta cuatro cosas:
//
//   1. Que quien lo lanza lo pida con ARCRIS_ACTUALIZABLE=1. Lo hacen livecd.sh
//      y el lanzador de la ISO de Arcris. Quien lo abre a mano desde el código
//      (./build/src/arcris) está desarrollando: no se le ofrece cambiar su
//      programa por el de GitHub.
//   2. Que no se acabe de actualizar (ARCRIS_RECIEN_ACTUALIZADO=1): evita que
//      una actualización pida otra sin fin si algo no cuadra.
//   3. Saber qué versión es esta: el commit grabado al compilar.
//   4. Tener con qué descargar y compilar.
static gboolean page1_update_possible(void)
{
    if (g_strcmp0(g_getenv("ARCRIS_ACTUALIZABLE"), "1") != 0)
        return FALSE;
    if (g_strcmp0(g_getenv("ARCRIS_RECIEN_ACTUALIZADO"), "1") == 0)
        return FALSE;
    if (!is_git_sha(ARCRIS_COMMIT))
        return FALSE;

    static const char *const TOOLS[] = { "bash", "git", "meson", "ninja", "cc" };
    for (gsize i = 0; i < G_N_ELEMENTS(TOOLS); i++) {
        gchar *path = g_find_program_in_path(TOOLS[i]);
        if (!path) {
            g_print("⏭ Falta '%s': no se buscan actualizaciones\n", TOOLS[i]);
            return FALSE;
        }
        g_free(path);
    }
    return TRUE;
}

static void update_internet_ui(gboolean has_internet)
{
    if (!g_page1_data) {
        g_print("❌ Error: datos de página nulos\n");
        return;
    }

    // En modo actualización no tocamos la UI de internet
    if (g_page1_data->is_update_mode) return;
    
    if (has_internet) {
        // Ocultar elementos de estado
        if (g_page1_data->internet_label)
            gtk_widget_set_visible(g_page1_data->internet_label, FALSE);
        if (g_page1_data->no_internet_label)
            gtk_widget_set_visible(g_page1_data->no_internet_label, FALSE);

        if (!g_page1_data->update_check_done && !page1_update_possible()) {
            // Ver page1_update_possible: se pasa directo al botón Iniciar.
            g_print("⏭ No se buscan actualizaciones en este arranque\n");
            g_page1_data->update_check_done = TRUE;
        }

        if (!g_page1_data->update_check_done) {
            // Primera vez con internet: verificar actualizaciones antes de mostrar Iniciar
            g_print("✅ Internet conectado - Verificando actualizaciones...\n");
            page1_start_update_check();
        } else {
            // Check ya realizado: mostrar botón Iniciar directamente
            g_print("✅ Internet conectado - Mostrando botón Iniciar\n");
            if (g_page1_data->spinner)
                gtk_widget_set_visible(g_page1_data->spinner, FALSE);
            if (g_page1_data->update_check_label)
                gtk_widget_set_visible(g_page1_data->update_check_label, FALSE);
            if (g_page1_data->start_button) {
                gtk_widget_set_visible(g_page1_data->start_button, TRUE);
                gtk_widget_set_sensitive(g_page1_data->start_button, TRUE);
                GtkRoot *root = gtk_widget_get_root(g_page1_data->start_button);
                if (root && GTK_IS_WINDOW(root))
                    gtk_window_set_default_widget(GTK_WINDOW(root), g_page1_data->start_button);
            }
        }
    } else {
        g_print("⚠️ Sin internet - Mostrando spinner y mensaje\n");
        
        // Ocultar botón
        if (g_page1_data->start_button) {
            gtk_widget_set_visible(g_page1_data->start_button, FALSE);
        }
        
        // Ocultar label inicial si está visible
        if (g_page1_data->internet_label) {
            gtk_widget_set_visible(g_page1_data->internet_label, FALSE);
        }
        
        // Mostrar spinner y mensaje de sin internet
        if (g_page1_data->spinner) {
            gtk_widget_set_visible(g_page1_data->spinner, TRUE);
        }
        if (g_page1_data->no_internet_label) {
            gtk_label_set_text(GTK_LABEL(g_page1_data->no_internet_label), i18n_t("¡Conéctese primero a Internet!"));
            gtk_widget_set_visible(g_page1_data->no_internet_label, TRUE);
        }
    }
}

// Función de monitoreo continuo de internet (callback del timer)
gboolean page1_check_internet_status(gpointer user_data)
{
    if (!g_page1_data) {
        g_print("❌ Error: datos de página nulos en monitoreo\n");
        return G_SOURCE_REMOVE;
    }

    connectivity_start_check();
    return G_SOURCE_CONTINUE;
}

// Arranca una sesión de monitoreo: comprobación inmediata + timer periódico
static void page1_begin_monitoring(void)
{
    g_print("🚀 Iniciando monitoreo de internet...\n");

    // La primera respuesta debe refrescar la UI aunque el estado no cambie
    g_connectivity_force_ui = TRUE;
    connectivity_start_check();

    g_page1_data->internet_monitor_id =
        g_timeout_add_seconds(3, page1_check_internet_status, NULL);
}

// Función para iniciar el monitoreo de internet (callback de timer inicial)
gboolean page1_start_internet_monitoring_callback(gpointer user_data)
{
    if (!g_page1_data) {
        g_print("❌ Error: no se puede iniciar monitoreo sin datos de página\n");
        return G_SOURCE_REMOVE;
    }

    // Limpiar el ID: este callback ya disparó, no se puede cancelar más
    g_page1_data->internet_monitor_initial_id = 0;

    // Si ya estamos en modo actualización, no iniciar monitoreo
    if (g_page1_data->is_update_mode) {
        g_print("⏭ Timer inicial de internet ignorado (modo actualización activo)\n");
        return G_SOURCE_REMOVE;
    }

    page1_begin_monitoring();
    return G_SOURCE_REMOVE;
}

// Función para iniciar el monitoreo de internet
void page1_start_internet_monitoring(void)
{
    if (!g_page1_data) {
        g_print("❌ Error: no se puede iniciar monitoreo sin datos de página\n");
        return;
    }

    // Detener monitoreo anterior si existe
    page1_stop_internet_monitoring();

    page1_begin_monitoring();
}

// Función para detener el monitoreo de internet
void page1_stop_internet_monitoring(void)
{
    if (!g_page1_data) return;

    if (g_page1_data->internet_monitor_initial_id > 0) {
        g_print("🛑 Cancelando timer inicial de internet\n");
        g_source_remove(g_page1_data->internet_monitor_initial_id);
        g_page1_data->internet_monitor_initial_id = 0;
    }
    if (g_page1_data->internet_monitor_id > 0) {
        g_print("🛑 Deteniendo monitoreo de internet\n");
        g_source_remove(g_page1_data->internet_monitor_id);
        g_page1_data->internet_monitor_id = 0;
    }
    connectivity_cancel();
}

// Callback para el botón "Iniciar"
static void page1_start_button_clicked(GtkButton *button, gpointer user_data)
{
    if (!g_page1_data) return;
    
    g_print("▶️ Botón Iniciar presionado\n");

    // Quitar el default widget para que no interfiera en páginas siguientes
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(button));
    if (root && GTK_IS_WINDOW(root)) {
        gtk_window_set_default_widget(GTK_WINDOW(root), NULL);
    }

    // Detener monitoreo de internet ya que vamos a la siguiente página
    page1_stop_internet_monitoring();
    
    AdwCarousel *carousel = g_page1_data->carousel;
    GtkRevealer *revealer = g_page1_data->revealer;
    
    // Mostrar los controles de navegación
    gtk_revealer_set_reveal_child(revealer, TRUE);
    
    // Mover a la siguiente página del carousel
    guint current_page = adw_carousel_get_position(carousel);
    guint total_pages = adw_carousel_get_n_pages(carousel);
    
    if (current_page + 1 < total_pages) {
        GtkWidget *next_page = adw_carousel_get_nth_page(carousel, current_page + 1);
        adw_carousel_scroll_to(carousel, next_page, 300); // 300 ms de duración para la animación
    }
}

// Función de inicialización de la página 1
void page1_init(GtkBuilder *builder, AdwCarousel *carousel, GtkRevealer *revealer)
{
    g_print("🏁 Inicializando página 1...\n");
    
    // Allocar memoria para los datos de la página
    g_page1_data = g_malloc0(sizeof(Page1Data));
    
    // Guardar referencias importantes
    g_page1_data->carousel = carousel;
    g_page1_data->revealer = revealer;
    g_page1_data->has_internet = FALSE;
    g_page1_data->internet_monitor_id = 0;
    g_page1_data->auto_configured = FALSE;
    
    // Cargar la página 1 desde el archivo UI
    GtkBuilder *page_builder = gtk_builder_new_from_resource("/org/gtk/arcris/page1.ui");
    GtkWidget *page1 = GTK_WIDGET(gtk_builder_get_object(page_builder, "page1"));
    
    // Obtener widgets específicos de la página
    g_page1_data->internet_label = GTK_WIDGET(gtk_builder_get_object(page_builder, "internet"));
    g_page1_data->spinner = GTK_WIDGET(gtk_builder_get_object(page_builder, "spinner"));
    g_page1_data->no_internet_label = GTK_WIDGET(gtk_builder_get_object(page_builder, "no_internet"));
    g_page1_data->update_check_label = GTK_WIDGET(gtk_builder_get_object(page_builder, "update_check_label"));
    g_page1_data->start_button = GTK_WIDGET(gtk_builder_get_object(page_builder, "start_button"));
    g_page1_data->status_page = ADW_STATUS_PAGE(gtk_builder_get_object(page_builder, "page1_status"));

    // Verificar que se cargaron todos los widgets correctamente
    if (!g_page1_data->internet_label || !g_page1_data->spinner ||
        !g_page1_data->no_internet_label || !g_page1_data->update_check_label ||
        !g_page1_data->start_button) {
        g_print("❌ Error: No se pudieron cargar todos los widgets de page1.ui\n");
        g_object_unref(page_builder);
        g_clear_pointer(&g_page1_data, g_free);
        return;
    }
    
    // Configurar estado inicial - mostrar mensaje de prueba
    gtk_label_set_text(GTK_LABEL(g_page1_data->internet_label), i18n_t("Probando Conexión a Internet..."));
    gtk_widget_set_visible(g_page1_data->internet_label, TRUE);
    gtk_widget_set_visible(g_page1_data->spinner, TRUE);
    gtk_widget_set_visible(g_page1_data->no_internet_label, FALSE);
    gtk_widget_set_visible(g_page1_data->start_button, FALSE);
    
    // Conectar señales del botón de inicio
    g_signal_connect(g_page1_data->start_button, "clicked", 
                     G_CALLBACK(page1_start_button_clicked), NULL);
    
    // Añadir la página al carousel
    adw_carousel_append(carousel, page1);
    
    // Liberar el builder de la página
    g_object_unref(page_builder);
    
    // Iniciar monitoreo de internet después de 1 segundo (guardar ID para poder cancelarlo)
    g_page1_data->internet_monitor_initial_id =
        g_timeout_add_seconds(1, page1_start_internet_monitoring_callback, NULL);
    
    g_print("✅ Página 1 inicializada correctamente\n");
}

void page1_update_language(void)
{
    if (!g_page1_data) return;

    if (g_page1_data->status_page)
        adw_status_page_set_description(g_page1_data->status_page,
            i18n_t("Instalación fácil de ArchLinux"));

    gtk_button_set_label(GTK_BUTTON(g_page1_data->start_button),
        i18n_t("Iniciar"));

    if (gtk_widget_get_visible(g_page1_data->internet_label))
        gtk_label_set_text(GTK_LABEL(g_page1_data->internet_label),
            i18n_t("Probando Conexión a Internet..."));

    if (gtk_widget_get_visible(g_page1_data->no_internet_label))
        gtk_label_set_text(GTK_LABEL(g_page1_data->no_internet_label),
            i18n_t("¡Conéctese primero a Internet!"));
}

// ── Actualización ──────────────────────────────────────────────────────────

// La actualización vive entera dentro del programa:
//
//   - el guion que descarga y compila va guardado en los recursos del binario
//     (data/actualizar.sh); aquí se copia a un archivo temporal y se ejecuta;
//   - baja la rama principal del repositorio COMPLETA (programa, scripts,
//     imágenes, .zip de configuración…) a ~/.local/share/arcris-actualizado
//     y la compila ahí, sin root y sin tocar el sistema;
//   - al terminar, este proceso se sustituye por el programa nuevo, lanzado
//     desde la carpeta nueva: como los datos se buscan en la carpeta de
//     trabajo, la versión nueva usa sus propios scripts.
//
// Si algo falla, se avisa y se sigue con la versión que hay.

static void page1_update_failed(const gchar *reason)
{
    g_warning("Actualización fallida: %s", reason ? reason : "desconocido");

    if (!g_page1_data) return;

    if (g_page1_data->spinner)
        gtk_widget_set_visible(g_page1_data->spinner, FALSE);
    if (g_page1_data->update_check_label) {
        gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
            i18n_t("Error durante la actualización. Revisa la conexión."));
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "dim-label");
        gtk_widget_add_css_class(g_page1_data->update_check_label, "error");
        gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
    }
    // Permitir continuar con la versión actual
    g_page1_data->is_update_mode = FALSE;
    page1_start_internet_monitoring();
}

// Carpeta de las versiones descargadas (~/.local/share/arcris-actualizado)
static gchar *page1_update_dir(void)
{
    return g_build_filename(g_get_user_data_dir(), ARCRIS_UPDATE_DIR, NULL);
}

// Sustituye este proceso por el programa recién compilado. Solo vuelve si no
// se pudo; en ese caso todo queda como estaba.
static void page1_exec_updated(void)
{
    gchar *base = page1_update_dir();
    gchar *dir = g_build_filename(base, "actual", NULL);
    gchar *bin = g_build_filename(dir, "build", "src", "arcris", NULL);
    gchar *old_dir = g_get_current_dir();

    if (g_file_test(bin, G_FILE_TEST_IS_EXECUTABLE) && chdir(dir) == 0) {
        g_print("🔄 Reiniciando con la versión nueva: %s\n", bin);
        g_setenv("ARCRIS_RECIEN_ACTUALIZADO", "1", TRUE);
        char *argv[] = { bin, NULL };
        execv(bin, argv);
        // Si execv vuelve, falló: se regresa a la carpeta de antes
        if (chdir(old_dir) != 0)
            g_warning("No se pudo volver a %s", old_dir);
        g_unsetenv("ARCRIS_RECIEN_ACTUALIZADO");
    }

    g_free(old_dir);
    g_free(bin);
    g_free(dir);
    g_free(base);
}

static void on_update_install_done(GObject *source, GAsyncResult *result,
                                   gpointer user_data)
{
    GSubprocess *proc = G_SUBPROCESS(source);
    gchar *script_path = user_data;     // copia temporal del guion
    GError *error = NULL;

    g_subprocess_wait_finish(proc, result, &error);

    if (script_path) {
        g_unlink(script_path);
        g_free(script_path);
    }

    gboolean success = (error == NULL) &&
                       g_subprocess_get_if_exited(proc) &&
                       (g_subprocess_get_exit_status(proc) == 0);

    if (success)
        page1_exec_updated();   // no vuelve si todo va bien

    gchar *base = page1_update_dir();
    gchar *reason = g_strdup_printf("ver %s/actualizacion.log", base);
    page1_update_failed(error ? error->message : reason);
    g_free(reason);
    g_free(base);

    if (error) g_error_free(error);
    g_object_unref(proc);
}

static void page1_start_update_install(void)
{
    if (!g_page1_data) return;

    // UI: spinner + mensaje de progreso
    if (g_page1_data->update_check_label) {
        gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
            i18n_t("Arcris se está actualizando..."));
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "warning");
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "error");
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "success");
        gtk_widget_add_css_class(g_page1_data->update_check_label, "dim-label");
        gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
    }
    if (g_page1_data->spinner)
        gtk_widget_set_visible(g_page1_data->spinner, TRUE);

    GError *error = NULL;

    // El guion sale de dentro del programa a un archivo temporal. (No se le
    // pasa a bash por la entrada estándar: git o meson podrían leerla.)
    GBytes *script = g_resources_lookup_data(ARCRIS_UPDATE_SCRIPT,
                                             G_RESOURCE_LOOKUP_FLAGS_NONE, &error);
    gchar *script_path = NULL;
    if (script) {
        gint fd = g_file_open_tmp("arcris-actualizar-XXXXXX.sh", &script_path, &error);
        if (fd >= 0) {
            close(fd);
            gsize size = 0;
            const gchar *data = g_bytes_get_data(script, &size);
            g_file_set_contents(script_path, data, size, &error);
        }
        g_bytes_unref(script);
    }
    if (error) {
        page1_update_failed(error->message);
        g_error_free(error);
        if (script_path) { g_unlink(script_path); g_free(script_path); }
        return;
    }

    gchar *base = page1_update_dir();
    GSubprocessLauncher *launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_setenv(launcher, "GIT_TERMINAL_PROMPT", "0", TRUE);
    GSubprocess *proc = g_subprocess_launcher_spawn(launcher, &error,
        "bash", script_path, ARCRIS_REMOTE_URL, base, NULL);
    g_object_unref(launcher);
    g_free(base);

    if (!proc) {
        page1_update_failed(error ? error->message : NULL);
        if (error) g_error_free(error);
        g_unlink(script_path);
        g_free(script_path);
        return;
    }

    g_subprocess_wait_async(proc, NULL, on_update_install_done, script_path);
}

static void on_update_run_response(AdwAlertDialog *dialog, const char *response,
                                   gpointer user_data)
{
    if (g_strcmp0(response, "update") == 0) {
        page1_start_update_install();
    } else {
        // Usuario canceló: volver al modo normal y mostrar Iniciar
        if (!g_page1_data) return;
        g_page1_data->is_update_mode = FALSE;
        if (g_page1_data->update_check_label)
            gtk_widget_set_visible(g_page1_data->update_check_label, FALSE);
        if (g_page1_data->start_button && g_page1_data->has_internet) {
            gtk_widget_set_visible(g_page1_data->start_button, TRUE);
            gtk_widget_set_sensitive(g_page1_data->start_button, TRUE);
            GtkRoot *root = gtk_widget_get_root(g_page1_data->start_button);
            if (root && GTK_IS_WINDOW(root))
                gtk_window_set_default_widget(GTK_WINDOW(root), g_page1_data->start_button);
        }
        page1_start_internet_monitoring();
    }
}

// Tiempo máximo para "git ls-remote". Sin límite, una red que acepta la
// conexión pero no responde dejaba el spinner girando indefinidamente.
#define UPDATE_CHECK_TIMEOUT_SECONDS 20

static guint g_update_check_timeout_id = 0;

static gboolean on_update_check_timeout(gpointer user_data)
{
    GSubprocess *proc = G_SUBPROCESS(user_data);

    g_update_check_timeout_id = 0;
    g_warning("git ls-remote superó %d s; se cancela la búsqueda de actualizaciones",
              UPDATE_CHECK_TIMEOUT_SECONDS);
    // Al morir el proceso, communicate termina y on_update_check_done
    // sigue el camino de error habitual.
    g_subprocess_force_exit(proc);
    return G_SOURCE_REMOVE;
}

// Reintentos de la consulta a GitHub (además del primer intento)
#define UPDATE_CHECK_MAX_ATTEMPTS  3
#define UPDATE_CHECK_RETRY_SECONDS 5

static guint g_update_check_attempt = 0;

static gboolean on_update_check_retry(gpointer user_data)
{
    if (g_page1_data)
        page1_start_update_check();
    return G_SOURCE_REMOVE;
}

// Un SHA-1 de git son exactamente 40 dígitos hexadecimales
static gboolean is_git_sha(const gchar *text)
{
    if (!text) return FALSE;
    for (int i = 0; i < 40; i++)
        if (!g_ascii_isxdigit(text[i])) return FALSE;
    return TRUE;
}

static void on_update_check_done(GObject *source, GAsyncResult *result,
                                 gpointer user_data)
{
    GSubprocess *proc = G_SUBPROCESS(source);
    gchar *stdout_buf = NULL;
    GError *error = NULL;

    if (g_update_check_timeout_id > 0) {
        g_source_remove(g_update_check_timeout_id);
        g_update_check_timeout_id = 0;
    }

    g_subprocess_communicate_utf8_finish(proc, result, &stdout_buf, NULL, &error);

    if (!g_page1_data) {
        g_free(stdout_buf);
        if (error) g_error_free(error);
        g_object_unref(proc);
        return;
    }

    // Ocultar spinner al terminar
    if (g_page1_data->spinner)
        gtk_widget_set_visible(g_page1_data->spinner, FALSE);

    if ((error || !is_git_sha(stdout_buf)) &&
        g_update_check_attempt < UPDATE_CHECK_MAX_ATTEMPTS) {
        // Red inestable: la consulta a GitHub puede fallar aunque haya
        // internet. Se repite unas pocas veces antes de darla por perdida;
        // mientras, se sigue viendo «Buscando actualizaciones…».
        g_update_check_attempt++;
        g_print("⚠️ No se pudo consultar GitHub; reintento %u de %d en %d s\n",
                g_update_check_attempt, UPDATE_CHECK_MAX_ATTEMPTS,
                UPDATE_CHECK_RETRY_SECONDS);
        if (g_page1_data->spinner)
            gtk_widget_set_visible(g_page1_data->spinner, TRUE);
        g_timeout_add_seconds(UPDATE_CHECK_RETRY_SECONDS, on_update_check_retry, NULL);
        if (error) g_error_free(error);
        g_free(stdout_buf);
        g_object_unref(proc);
        return;
    }

    if (error || !is_git_sha(stdout_buf)) {
        // No se pudo conectar o git no disponible
        if (g_page1_data->update_check_label) {
            gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
                i18n_t("Error al verificar actualizaciones. ¿Hay internet?"));
            gtk_widget_remove_css_class(g_page1_data->update_check_label, "dim-label");
            gtk_widget_add_css_class(g_page1_data->update_check_label, "error");
            gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
        }
        // Volver al modo normal para que el monitoreo de internet funcione
        g_page1_data->update_check_done = TRUE;
        g_page1_data->is_update_mode = FALSE;
        page1_start_internet_monitoring();
        if (error) g_error_free(error);
        g_free(stdout_buf);
        g_object_unref(proc);
        return;
    }

    // El output de git ls-remote es: "<sha>\tHEAD\n"
    gchar *remote_sha = g_strndup(stdout_buf, 40);

    // El commit de este programa quedó grabado al compilar (commit.h)
    gboolean has_updates = (g_strcmp0(remote_sha, ARCRIS_COMMIT) != 0);
    g_print("🔎 Versión local %.12s, en GitHub %.12s\n", ARCRIS_COMMIT, remote_sha);

    GtkRoot *root = gtk_widget_get_root(g_page1_data->spinner);

    if (has_updates) {
        g_page1_data->update_check_done = TRUE;
        if (g_page1_data->update_check_label) {
            gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
                i18n_t("¡Hay una actualización disponible!"));
            gtk_widget_remove_css_class(g_page1_data->update_check_label, "dim-label");
            gtk_widget_add_css_class(g_page1_data->update_check_label, "warning");
            gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
        }

        if (root && GTK_IS_WINDOW(root)) {
            AdwAlertDialog *dlg = ADW_ALERT_DIALOG(
                adw_alert_dialog_new(
                    i18n_t("Actualización Disponible"),
                    i18n_t("Se encontraron nuevas actualizaciones de Arcris.\n¿Desea actualizar ahora?")));
            adw_alert_dialog_add_responses(dlg,
                "cancel", i18n_t("Cancelar"),
                "update", i18n_t("Actualizar"),
                NULL);
            adw_alert_dialog_set_response_appearance(dlg, "update",
                                                     ADW_RESPONSE_SUGGESTED);
            g_signal_connect(dlg, "response",
                             G_CALLBACK(on_update_run_response), NULL);
            adw_dialog_present(ADW_DIALOG(dlg), GTK_WIDGET(root));
        }
    } else {
        if (g_page1_data->update_check_label) {
            gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
                               i18n_t("Arcris está al día ✓"));
            gtk_widget_remove_css_class(g_page1_data->update_check_label, "dim-label");
            gtk_widget_add_css_class(g_page1_data->update_check_label, "success");
            gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
        }
        // Volver al modo normal para que el monitoreo de internet funcione
        g_page1_data->update_check_done = TRUE;
        g_page1_data->is_update_mode = FALSE;
        page1_start_internet_monitoring();
    }

    g_free(remote_sha);
    g_free(stdout_buf);
    g_object_unref(proc);
}

void page1_start_update_check(void)
{
    if (!g_page1_data) return;

    // Activar modo actualización: bloquea update_internet_ui
    g_page1_data->is_update_mode = TRUE;

    // Durante la búsqueda/instalación el monitoreo no hace nada útil
    page1_stop_internet_monitoring();

    // Preparar UI para modo búsqueda
    if (g_page1_data->internet_label)
        gtk_widget_set_visible(g_page1_data->internet_label, FALSE);
    if (g_page1_data->no_internet_label)
        gtk_widget_set_visible(g_page1_data->no_internet_label, FALSE);
    if (g_page1_data->start_button)
        gtk_widget_set_visible(g_page1_data->start_button, FALSE);
    if (g_page1_data->update_check_label) {
        gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
            i18n_t("Buscando actualizaciones desde repositorio del proyecto..."));
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "error");
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "warning");
        gtk_widget_remove_css_class(g_page1_data->update_check_label, "success");
        gtk_widget_add_css_class(g_page1_data->update_check_label, "dim-label");
        gtk_widget_set_visible(g_page1_data->update_check_label, TRUE);
    }
    if (g_page1_data->spinner)
        gtk_widget_set_visible(g_page1_data->spinner, TRUE);

    // Lanzar git ls-remote de forma asíncrona
    GError *error = NULL;
    GSubprocessLauncher *launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    // Nunca pedir credenciales por terminal: la app no tiene dónde mostrarlas
    g_subprocess_launcher_setenv(launcher, "GIT_TERMINAL_PROMPT", "0", TRUE);
    GSubprocess *proc = g_subprocess_launcher_spawn(launcher, &error,
        "git", "ls-remote", ARCRIS_REMOTE_URL, "HEAD",
        NULL);
    g_object_unref(launcher);

    if (!proc) {
        g_warning("No se pudo lanzar git ls-remote: %s",
                  error ? error->message : "desconocido");
        if (error) g_error_free(error);
        if (g_page1_data->spinner)
            gtk_widget_set_visible(g_page1_data->spinner, FALSE);
        if (g_page1_data->update_check_label) {
            gtk_label_set_text(GTK_LABEL(g_page1_data->update_check_label),
                i18n_t("Error: git no encontrado en el sistema"));
            gtk_widget_remove_css_class(g_page1_data->update_check_label, "dim-label");
            gtk_widget_add_css_class(g_page1_data->update_check_label, "error");
        }
        // Sin git no se puede comprobar: volver al modo normal para que
        // aparezca el botón Iniciar en lugar de quedarse bloqueado.
        g_page1_data->update_check_done = TRUE;
        g_page1_data->is_update_mode = FALSE;
        page1_start_internet_monitoring();
        return;
    }

    g_update_check_timeout_id = g_timeout_add_seconds_full(
        G_PRIORITY_DEFAULT, UPDATE_CHECK_TIMEOUT_SECONDS,
        on_update_check_timeout, g_object_ref(proc), g_object_unref);

    g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_update_check_done, NULL);
}

// ── Fin Actualización ───────────────────────────────────────────────────────

// Función de limpieza de recursos
void page1_cleanup(Page1Data *data)
{
    g_print("🧹 Limpiando recursos de página 1...\n");
    
    // Detener monitoreo de internet
    page1_stop_internet_monitoring();

    if (g_update_check_timeout_id > 0) {
        g_source_remove(g_update_check_timeout_id);
        g_update_check_timeout_id = 0;
    }

    // Liberar memoria
    if (g_page1_data) {
        g_free(g_page1_data);
        g_page1_data = NULL;
    }
    
    g_print("✅ Limpieza de página 1 completada\n");
}