#include "window_system.h"
#include "variables_utils.h"
#include "config.h"
#include "i18n.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>

// Variable global para la instancia
static WindowSystemData *g_system_instance = NULL;


WindowSystemData* window_system_new(void)
{
    WindowSystemData *data = g_new0(WindowSystemData, 1);
    if (!data) {
        LOG_ERROR("No se pudo asignar memoria para WindowSystemData");
        return NULL;
    }

    // Inicializar valores por defecto
    data->filesystems_enabled = FALSE;
    data->compression_enabled = FALSE;
    data->video_codecs_enabled = FALSE;
    data->is_initialized = FALSE;
    data->is_visible = FALSE;

    LOG_INFO("Nueva instancia de WindowSystemData creada");
    return data;
}

void window_system_init(WindowSystemData *data)
{
    if (!data) {
        LOG_ERROR("WindowSystemData es NULL en init");
        return;
    }

    // Cargar el builder desde recursos
    data->builder = gtk_builder_new_from_resource("/org/gtk/arcris/window_system.ui");
    if (!data->builder) {
        LOG_ERROR("No se pudo cargar el builder de window_system.ui");
        return;
    }

    // Cargar widgets desde el builder
    window_system_load_widgets_from_builder(data);

    // Configurar widgets
    window_system_setup_widgets(data);

    // Conectar señales
    window_system_connect_signals(data);

    // Cargar configuración
    window_system_load_configuration(data);

    data->is_initialized = TRUE;
    window_system_update_language(data);
    LOG_INFO("WindowSystemData inicializada correctamente");
}

void window_system_cleanup(WindowSystemData *data)
{
    if (!data) return;

    if (data->window && data->is_visible) {
        gtk_widget_set_visible(GTK_WIDGET(data->window), FALSE);
    }

    if (data->builder) {
        g_object_unref(data->builder);
        data->builder = NULL;
    }

    g_free(data);
    LOG_INFO("WindowSystemData limpiada");
}

// Devuelve la instancia solo si ya existe (no la crea ni lanza la detección)
WindowSystemData* window_system_peek_instance(void)
{
    return g_system_instance;
}

WindowSystemData* window_system_get_instance(void)
{
    if (!g_system_instance) {
        g_system_instance = window_system_new();
        if (g_system_instance) {
            window_system_init(g_system_instance);
        }
    }
    return g_system_instance;
}

void window_system_load_widgets_from_builder(WindowSystemData *data)
{
    if (!data || !data->builder) {
        LOG_ERROR("Datos inválidos en window_system_load_widgets_from_builder");
        return;
    }

    // Cargar ventana principal
    data->window = ADW_APPLICATION_WINDOW(gtk_builder_get_object(data->builder, "appBaseListWindow"));

    // Cargar botones del header
    data->close_button = GTK_BUTTON(gtk_builder_get_object(data->builder, "close_button"));
    data->save_button = GTK_BUTTON(gtk_builder_get_object(data->builder, "save_button"));
    data->window_title = ADW_WINDOW_TITLE(gtk_builder_get_object(data->builder, "system_window_title"));

    // Cargar widgets de configuración

    // Buscar switches (usando nombres genéricos ya que no están definidos específicamente en el UI)
    GObject *obj;
    obj = gtk_builder_get_object(data->builder, "filesystems_switch");
    if (obj && ADW_IS_SWITCH_ROW(obj)) {
        data->filesystems_switch = ADW_SWITCH_ROW(obj);
    }

    obj = gtk_builder_get_object(data->builder, "compression_switch");
    if (obj && ADW_IS_SWITCH_ROW(obj)) {
        data->compression_switch = ADW_SWITCH_ROW(obj);
    }

    obj = gtk_builder_get_object(data->builder, "video_codecs_switch");
    if (obj && ADW_IS_SWITCH_ROW(obj)) {
        data->video_codecs_switch = ADW_SWITCH_ROW(obj);
    }

    // Verificar widgets críticos
    if (!data->window) LOG_WARNING("No se pudo obtener la ventana principal");
    if (!data->close_button) LOG_WARNING("No se pudo obtener close_button");
    if (!data->save_button) LOG_WARNING("No se pudo obtener save_button");

    LOG_INFO("Widgets cargados desde el builder");
}

void window_system_setup_widgets(WindowSystemData *data)
{
    if (!data) return;


    // Configurar switches
    if (data->filesystems_switch) {
        adw_switch_row_set_active(data->filesystems_switch, data->filesystems_enabled);
    }

    if (data->compression_switch) {
        adw_switch_row_set_active(data->compression_switch, data->compression_enabled);
    }

    if (data->video_codecs_switch) {
        adw_switch_row_set_active(data->video_codecs_switch, data->video_codecs_enabled);
    }

    LOG_INFO("Widgets configurados");
}

static gboolean on_system_close_request(GtkWindow *window, gpointer user_data);

void window_system_connect_signals(WindowSystemData *data)
{
    if (!data) return;

    // Cerrar la ventana desde fuera (Alt+F4, gestor de ventanas) también guarda
    if (data->window)
        g_signal_connect(data->window, "close-request",
                         G_CALLBACK(on_system_close_request), data);

    // Conectar botones del header
    if (data->close_button) {
        g_signal_connect(data->close_button, "clicked",
                        G_CALLBACK(on_system_close_button_clicked), data);
    }

    if (data->save_button) {
        g_signal_connect(data->save_button, "clicked",
                        G_CALLBACK(on_system_save_button_clicked), data);
    }


    // Conectar switches
    if (data->filesystems_switch) {
        g_signal_connect(data->filesystems_switch, "notify::active",
                        G_CALLBACK(on_filesystems_switch_toggled), data);
    }

    if (data->compression_switch) {
        g_signal_connect(data->compression_switch, "notify::active",
                        G_CALLBACK(on_compression_switch_toggled), data);
    }

    if (data->video_codecs_switch) {
        g_signal_connect(data->video_codecs_switch, "notify::active",
                        G_CALLBACK(on_video_codecs_switch_toggled), data);
    }

    LOG_INFO("Señales conectadas");
}

void window_system_show(WindowSystemData *data, GtkWindow *parent)
{
    if (!data || !data->window) {
        LOG_ERROR("Datos inválidos en window_system_show");
        return;
    }

    // Configurar ventana padre
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(data->window), parent);
    }

    // Cargar variables desde archivo antes de mostrar
    load_system_variables_from_file();
    
    // Mostrar la ventana
    gtk_window_present(GTK_WINDOW(data->window));
    data->is_visible = TRUE;
    
    LOG_INFO("Ventana del sistema mostrada");
}

void window_system_hide(WindowSystemData *data)
{
    if (!data || !data->window) return;

    gtk_widget_set_visible(GTK_WIDGET(data->window), FALSE);
    data->is_visible = FALSE;

    LOG_INFO("Ventana del sistema ocultada");
}

void window_system_load_configuration(WindowSystemData *data)
{
    if (!data) return;

    // TODO: Cargar configuración desde archivo de configuración
    // Por ahora usar valores por defecto

    LOG_INFO("Configuración del sistema cargada");
}

void window_system_save_configuration(WindowSystemData *data)
{
    if (!data) return;

    // TODO: Guardar configuración en archivo

    LOG_INFO("Configuración del sistema guardada");
}

// Callbacks
void on_system_close_button_clicked(GtkButton *button, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;
    if (!data) return;

    // «Cerrar» guarda igual que «Guardar». Antes descartaba lo elegido sin
    // avisar, y lo que se había marcado no llegaba a instalarse.
    on_system_save_button_clicked(button, user_data);

    // Si no se pudo guardar, «Guardar» deja la ventana abierta; «Cerrar» cierra siempre
    if (data->window && gtk_widget_get_visible(GTK_WIDGET(data->window)))
        window_system_hide(data);
}

// Cierre de la ventana desde fuera (Alt+F4, gestor de ventanas): también guarda
static gboolean on_system_close_request(GtkWindow *window, gpointer user_data)
{
    on_system_close_button_clicked(NULL, user_data);
    return TRUE;    // la ventana ya está oculta: que GTK no haga nada más
}

void on_system_save_button_clicked(GtkButton *button, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;
    if (!data) return;

    window_system_save_configuration(data);
    save_system_variables_to_file();
    window_system_hide(data);
    LOG_INFO("Configuración guardada y ventana cerrada");
}


void on_filesystems_switch_toggled(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;
    if (!data || !ADW_IS_SWITCH_ROW(object)) return;

    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(object));
    data->filesystems_enabled = active;
    
    LOG_INFO("Sistemas de archivos %s", active ? "habilitados" : "deshabilitados");
    
    // Guardar automáticamente en variables.sh
    save_system_variables_to_file();
}

void on_compression_switch_toggled(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;
    if (!data || !ADW_IS_SWITCH_ROW(object)) return;

    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(object));
    data->compression_enabled = active;
    
    LOG_INFO("Compresión %s", active ? "habilitada" : "deshabilitada");
    
    // Guardar automáticamente en variables.sh
    save_system_variables_to_file();
}

void on_video_codecs_switch_toggled(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;
    if (!data || !ADW_IS_SWITCH_ROW(object)) return;

    gboolean active = adw_switch_row_get_active(ADW_SWITCH_ROW(object));
    data->video_codecs_enabled = active;
    
    LOG_INFO("Códecs de video %s", active ? "habilitados" : "deshabilitados");
    
    // Guardar automáticamente en variables.sh
    save_system_variables_to_file();
}

// Funciones de acceso

gboolean window_system_get_filesystems_enabled(void)
{
    WindowSystemData *data = window_system_get_instance();
    return data ? data->filesystems_enabled : FALSE;
}

gboolean window_system_get_compression_enabled(void)
{
    WindowSystemData *data = window_system_get_instance();
    return data ? data->compression_enabled : FALSE;
}

gboolean window_system_get_video_codecs_enabled(void)
{
    WindowSystemData *data = window_system_get_instance();
    return data ? data->video_codecs_enabled : FALSE;
}

// Funciones de utilidad


// TRUE mientras load_system_variables_from_file aplica valores a los widgets
static gboolean g_system_loading = FALSE;

void load_system_variables_from_file(void)
{
    WindowSystemData *data = window_system_get_instance();
    if (!data) {
        LOG_ERROR("No se pudo obtener la instancia de WindowSystemData para cargar variables");
        return;
    }

    LOG_INFO("=== load_system_variables_from_file INICIADO ===");

    // Variables por defecto
    gboolean filesystems_enabled = FALSE;
    gboolean compression_enabled = FALSE;
    gboolean video_codecs_enabled = FALSE;

    // Leer del estado en memoria (una tabla hash; ya no se abre el archivo)
    GHashTable *vars = vars_load_all();
    const gchar *value;

    if ((value = g_hash_table_lookup(vars, "FILESYSTEMS_ENABLED")))
        filesystems_enabled = (g_strcmp0(value, "true") == 0);
    if ((value = g_hash_table_lookup(vars, "COMPRESSION_ENABLED")))
        compression_enabled = (g_strcmp0(value, "true") == 0);
    if ((value = g_hash_table_lookup(vars, "VIDEO_CODECS_ENABLED")))
        video_codecs_enabled = (g_strcmp0(value, "true") == 0);

    g_hash_table_unref(vars);

    // Actualizar datos internos
    data->filesystems_enabled = filesystems_enabled;
    data->compression_enabled = compression_enabled;
    data->video_codecs_enabled = video_codecs_enabled;

    // Actualizar widgets UI si están disponibles. Cada set_* dispara su
    // handler de cambio; mientras se carga no deben reescribir el archivo.
    g_system_loading = TRUE;
    if (data->filesystems_switch) {
        adw_switch_row_set_active(data->filesystems_switch, filesystems_enabled);
    }
    if (data->compression_switch) {
        adw_switch_row_set_active(data->compression_switch, compression_enabled);
    }
    if (data->video_codecs_switch) {
        adw_switch_row_set_active(data->video_codecs_switch, video_codecs_enabled);
    }
    g_system_loading = FALSE;

    LOG_INFO("=== load_system_variables_from_file FINALIZADO ===");
}

static void apply_system_vars(GString *content, gpointer user_data)
{
    WindowSystemData *data = (WindowSystemData *)user_data;

    // El shell del sistema (SYSTEM_SHELL) se elige ahora en la ventana Extras
    if (data->filesystems_switch)
        vars_upsert_after(content, "FILESYSTEMS_ENABLED",
                          adw_switch_row_get_active(data->filesystems_switch) ? "true" : "false",
                          "ESSENTIAL_APPS_ENABLED");

    if (data->compression_switch)
        vars_upsert_after(content, "COMPRESSION_ENABLED",
                          adw_switch_row_get_active(data->compression_switch) ? "true" : "false",
                          "FILESYSTEMS_ENABLED");

    if (data->video_codecs_switch)
        vars_upsert_after(content, "VIDEO_CODECS_ENABLED",
                          adw_switch_row_get_active(data->video_codecs_switch) ? "true" : "false",
                          "COMPRESSION_ENABLED");
}

void save_system_variables_to_file(void)
{
    WindowSystemData *data = window_system_get_instance();
    if (!data) {
        LOG_ERROR("No se pudo obtener la instancia de WindowSystemData para guardar variables");
        return;
    }
    if (g_system_loading) return;
    if (!vars_update(apply_system_vars, data))
        LOG_WARNING("No se pudo guardar variables del sistema");
}

void window_system_update_language(WindowSystemData *data)
{
    if (!data) return;

    if (data->close_button)
        gtk_button_set_label(data->close_button,
            i18n_t("Cerrar"));
    if (data->save_button)
        gtk_button_set_label(data->save_button,
            i18n_t("Guardar"));
    if (data->window_title)
        adw_window_title_set_title(data->window_title,
            i18n_t("Aplicaciones Base"));
    if (data->filesystems_switch) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->filesystems_switch),
            i18n_t("Sistemas de archivos"));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(data->filesystems_switch),
            i18n_t("Lectura y formateo de todo tipo de discos                Android, Btrfs, VFAT, ReiserFS, exFat, etc"));
    }
    if (data->compression_switch) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->compression_switch),
            i18n_t("Compresión y Descompresión de archivos"));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(data->compression_switch),
            i18n_t("7zip, tar, unrar, zip, unarchiver"));
    }
    if (data->video_codecs_switch) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->video_codecs_switch),
            i18n_t("Códecs de video"));
        adw_action_row_set_subtitle(ADW_ACTION_ROW(data->video_codecs_switch),
            i18n_t("Lectura de todos los formatos de vídeo"));
    }
}
