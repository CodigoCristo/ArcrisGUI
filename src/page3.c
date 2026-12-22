#include "page3.h"
#include "variables_utils.h"
#include "i18n.h"

#include "disk_manager.h"
#include "partition_manual.h"
#include "config.h"
#include <stdio.h>
#include <stdlib.h>

// Variable global para datos de la página 3
static Page3Data *g_page3_data = NULL;
static DiskManager *g_disk_manager = NULL;

// Funciones privadas
static void page3_setup_disk_manager(Page3Data *data, GtkBuilder *page_builder);
static gboolean page3_validate_selection(Page3Data *data);
static void page3_save_configuration(Page3Data *data);


// Función principal de inicialización de la página 3
void page3_init(GtkBuilder *builder, AdwCarousel *carousel, GtkRevealer *revealer)
{
    // Allocar memoria para los datos de la página
    g_page3_data = g_malloc0(sizeof(Page3Data));

    // Guardar referencias importantes
    g_page3_data->carousel = carousel;
    g_page3_data->revealer = revealer;

    // Cargar la página 3 desde el archivo UI
    GtkBuilder *page_builder = gtk_builder_new_from_resource("/org/gtk/arcris/page3.ui");
    GtkWidget *page3 = GTK_WIDGET(gtk_builder_get_object(page_builder, "navigation_view"));

    if (!page3) {
        LOG_ERROR("No se pudo cargar la página 3 desde el archivo UI");
        g_object_unref(page_builder);
        return;
    }

    // Obtener widgets específicos de la página
    g_page3_data->main_content = page3;
    g_page3_data->navigation_view = ADW_NAVIGATION_VIEW(gtk_builder_get_object(page_builder, "navigation_view"));
    g_page3_data->disk_combo = ADW_COMBO_ROW(gtk_builder_get_object(page_builder, "disk_combo"));
    g_page3_data->auto_partition_radio = GTK_CHECK_BUTTON(gtk_builder_get_object(page_builder, "auto_partition_radio"));
    g_page3_data->manual_partition_radio = GTK_CHECK_BUTTON(gtk_builder_get_object(page_builder, "manual_partition_radio"));
    g_page3_data->refresh_button = GTK_BUTTON(gtk_builder_get_object(page_builder, "refresh_button"));
    g_page3_data->configure_partitions_button = GTK_BUTTON(gtk_builder_get_object(page_builder, "configure_partitions_button"));
    g_page3_data->configure_disk_button = GTK_BUTTON(gtk_builder_get_object(page_builder, "configure_disk_button"));

    // Obtener widgets de traducción (página principal de selección)
    g_page3_data->status_page = ADW_STATUS_PAGE(gtk_builder_get_object(page_builder, "page3_status"));
    g_page3_data->group_disco_lista = ADW_PREFERENCES_GROUP(gtk_builder_get_object(page_builder, "group_disco_lista"));
    g_page3_data->group_opciones = ADW_PREFERENCES_GROUP(gtk_builder_get_object(page_builder, "group_opciones"));
    g_page3_data->auto_partition_row = ADW_ACTION_ROW(gtk_builder_get_object(page_builder, "auto_partition_row"));
    g_page3_data->manual_partition_row = ADW_ACTION_ROW(gtk_builder_get_object(page_builder, "manual_partition_row"));

    // Verificar que todos los widgets se obtuvieron correctamente
    if (!g_page3_data->navigation_view || !g_page3_data->disk_combo || !g_page3_data->auto_partition_radio ||
        !g_page3_data->manual_partition_radio ||
        !g_page3_data->refresh_button || !g_page3_data->configure_partitions_button ||
        !g_page3_data->configure_disk_button) {
        LOG_ERROR("No se pudieron obtener todos los widgets necesarios de la página 3");
        g_object_unref(page_builder);
        return;
    }

    // Configurar administrador de discos
    page3_setup_disk_manager(g_page3_data, page_builder);

    // Realizar configuraciones iniciales específicas de la página 3
    page3_setup_widgets(g_page3_data);
    page3_load_data(g_page3_data);

    // Conectar señales para navegación interna
    g_signal_connect(g_page3_data->configure_partitions_button, "clicked",
                     G_CALLBACK(on_page3_configure_partitions_clicked), g_page3_data);
    g_signal_connect(g_page3_data->manual_partition_radio, "toggled",
                     G_CALLBACK(on_page3_partition_mode_changed), g_page3_data);
    g_signal_connect(g_page3_data->auto_partition_radio, "toggled",
                     G_CALLBACK(on_page3_partition_mode_changed), g_page3_data);
    g_signal_connect(g_page3_data->configure_disk_button, "clicked",
                     G_CALLBACK(on_page3_configure_disk_clicked), g_page3_data);

    // Crear botones de navegación
    page3_create_navigation_buttons(g_page3_data);

    // Añadir la página al carousel
    adw_carousel_append(carousel, page3);

    // Liberar el builder de la página
    g_object_unref(page_builder);

    // Inicializar variables del disco en variables.sh (solo si no existen)
    window_disk_init_variables();

    // Inicializar sub-ventana de configuración del disco
    g_page3_data->window_disk = window_disk_new();
    window_disk_init(g_page3_data->window_disk);

    // Establecer modo por defecto automáticamente
    page3_save_partition_mode("auto");

    // Cargar modo de particionado desde variables.sh
    page3_load_partition_mode(g_page3_data);

    LOG_INFO("Página 3 (Selección de Disco) inicializada correctamente");
}

// Función de limpieza
void page3_cleanup(Page3Data *data)
{
    if (g_page3_data) {
        // Cerrar el editor de particionado manual
        partition_manual_reset();

        // Liberar el administrador de discos
        if (g_disk_manager) {
            disk_manager_free(g_disk_manager);
            g_disk_manager = NULL;
        }

        g_free(g_page3_data);
        g_page3_data = NULL;
        LOG_INFO("Página 3 limpiada correctamente");
    }
}

// Configurar el administrador de discos
static void page3_setup_disk_manager(Page3Data *data, GtkBuilder *page_builder)
{
    if (!data) return;

    // Crear el administrador de discos
    g_disk_manager = disk_manager_new();
    if (!g_disk_manager) {
        LOG_ERROR("No se pudo crear el DiskManager");
        return;
    }

    // Inicializar widgets del administrador de discos
    if (!disk_manager_init(g_disk_manager, page_builder)) {
        LOG_ERROR("No se pudieron inicializar los widgets del DiskManager");
        disk_manager_free(g_disk_manager);
        g_disk_manager = NULL;
        return;
    }

    LOG_INFO("DiskManager configurado correctamente para la página 3");
}

// Función para configurar widgets
void page3_setup_widgets(Page3Data *data)
{
    if (!data) return;

    // Configurar estado inicial de los radio buttons
    gtk_check_button_set_active(data->auto_partition_radio, TRUE);

    // Configurar estado inicial del botón de configurar particiones
    if (data->configure_partitions_button) {
        gtk_widget_set_sensitive(GTK_WIDGET(data->configure_partitions_button), FALSE);
    }

    // Obtener los widgets AdwActionRow correctos navegando por el árbol de widgets
    GtkWidget *auto_partition_row = GTK_WIDGET(data->auto_partition_radio);
    while (auto_partition_row && !ADW_IS_ACTION_ROW(auto_partition_row)) {
        auto_partition_row = gtk_widget_get_parent(auto_partition_row);
    }

}

// Función para cargar datos
void page3_load_data(Page3Data *data)
{
    if (!data || !g_disk_manager) return;

    // Cargar configuración guardada desde variables.sh
    disk_manager_load_from_variables(g_disk_manager);

    // Auto-seleccionar siempre la opción 0 del disk_combo
    page3_auto_select_disk_option_1();

    // Actualizar UI según la configuración cargada
    const char *selected_disk = disk_manager_get_selected_disk(g_disk_manager);
    if (selected_disk) {
        LOG_INFO("Disco previamente seleccionado: %s", selected_disk);
    }

    // Configurar modo de particionado por defecto
    if (data->auto_partition_radio) {
        gtk_check_button_set_active(data->auto_partition_radio, TRUE);
    }

    LOG_INFO("Datos de la página 3 cargados");
}

// Validar selección antes de continuar
static gboolean page3_validate_selection(Page3Data *data)
{
    if (!data || !g_disk_manager) return FALSE;

    // Verificar que se haya seleccionado un disco
    const char *selected_disk = disk_manager_get_selected_disk(g_disk_manager);
    if (!selected_disk) {
        LOG_WARNING("No se ha seleccionado ningún disco");

        // Mostrar mensaje de error al usuario
        AdwDialog *dialog = adw_alert_dialog_new(
            i18n_t("Disco no seleccionado"),
            i18n_t("Por favor selecciona un disco para continuar")
        );

        adw_alert_dialog_add_response(ADW_ALERT_DIALOG(dialog), "ok", i18n_t("Aceptar"));
        adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dialog), "ok");
        adw_dialog_present(dialog, NULL);

        return FALSE;
    }

    // Verificar que se haya seleccionado un modo de particionado
    if (data->auto_partition_radio && gtk_check_button_get_active(data->auto_partition_radio)) {
        LOG_INFO("Modo de particionado seleccionado: Auto Partition");
    } else if (data->manual_partition_radio && gtk_check_button_get_active(data->manual_partition_radio)) {
        LOG_INFO("Modo de particionado seleccionado: Manual Partition");
    }

    return TRUE;
}

// ¿Puede el usuario avanzar desde esta página? Consulta sin efectos (no
// muestra diálogos): la usa la barra de navegación para decidir si el botón
// "Siguiente" debe estar activo.
gboolean page3_can_continue(void)
{
    if (!g_page3_data || !g_disk_manager) return FALSE;

    // Sin disco seleccionado no hay nada que instalar
    if (!disk_manager_get_selected_disk(g_disk_manager)) return FALSE;

    // Particionado manual: hace falta una partición raíz en el diseño
    if (g_page3_data->manual_partition_radio &&
        gtk_check_button_get_active(g_page3_data->manual_partition_radio)) {
        return partition_manual_is_configured();
    }

    return TRUE;
}

// Guardar configuración actual
static void page3_save_configuration(Page3Data *data)
{
    if (!data || !g_disk_manager) return;

    // Guardar configuración en variables.sh
    if (disk_manager_save_to_variables(g_disk_manager)) {
        const char *selected_disk = disk_manager_get_selected_disk(g_disk_manager);
        if (selected_disk) {
            LOG_INFO("Configuración de disco guardada: %s", selected_disk);
        }
    } else {
        LOG_WARNING("No se pudo guardar la configuración de disco");
    }
}

// Función para avanzar a la siguiente página
gboolean page3_go_to_next_page(Page3Data *data)
{
    if (!data || !g_disk_manager) return FALSE;

    // Validar selección
    if (!page3_validate_selection(data)) {
        return FALSE;
    }


    // Guardar configuración
    page3_save_configuration(data);

    // Ir siempre a page4 (la siguiente página en secuencia)
    const char *selected_disk = disk_manager_get_selected_disk(g_disk_manager);
    LOG_INFO("Dirigiendo a página 4 para disco: %s", selected_disk);

    // Ir a page4 (índice 3 en el carousel)
    if (data->carousel) {
        GtkWidget *page4 = adw_carousel_get_nth_page(data->carousel, 3);
        if (page4) {
            adw_carousel_scroll_to(data->carousel, page4, TRUE);
            // La actualización del disco ahora se maneja internamente en page3
        } else {
            LOG_ERROR("No se pudo encontrar page4 en el carousel");
        }
    }

    return TRUE;
}

// Función para obtener el disco seleccionado (para uso externo)
const char* page3_get_selected_disk(void)
{
    if (!g_disk_manager) return NULL;
    return disk_manager_get_selected_disk(g_disk_manager);
}

// Función para crear botones de navegación programáticamente
void page3_create_navigation_buttons(Page3Data *data)
{
    if (!data || !data->main_content) return;

    // Crear el contenedor de navegación
    GtkWidget *navigation_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_top(navigation_box, 24);
    gtk_widget_set_halign(navigation_box, GTK_ALIGN_FILL);
    gtk_widget_set_hexpand(navigation_box, TRUE);

    // Crear botón atrás
    GtkButton *back_button = GTK_BUTTON(gtk_button_new_with_label("Atrás"));
    gtk_widget_set_halign(GTK_WIDGET(back_button), GTK_ALIGN_START);
    gtk_widget_add_css_class(GTK_WIDGET(back_button), "pill");

    // Crear espaciador
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);

    // Crear botón siguiente
    GtkButton *next_button = GTK_BUTTON(gtk_button_new_with_label("Siguiente"));
    gtk_widget_set_halign(GTK_WIDGET(next_button), GTK_ALIGN_END);
    gtk_widget_add_css_class(GTK_WIDGET(next_button), "pill");
    gtk_widget_add_css_class(GTK_WIDGET(next_button), "suggested-action");

    // Agregar widgets al contenedor
    gtk_box_append(GTK_BOX(navigation_box), GTK_WIDGET(back_button));
    gtk_box_append(GTK_BOX(navigation_box), spacer);
    gtk_box_append(GTK_BOX(navigation_box), GTK_WIDGET(next_button));

    // Conectar señales
    g_signal_connect(back_button, "clicked",
                     G_CALLBACK(on_page3_back_button_clicked), data);
    g_signal_connect(next_button, "clicked",
                     G_CALLBACK(on_page3_next_button_clicked), data);

    // Buscar el contenedor principal de page3 y agregar navegación
    GtkWidget *status_page = gtk_widget_get_first_child(data->main_content);
    if (status_page) {
        GtkWidget *status_child = gtk_widget_get_first_child(status_page);
        if (status_child && GTK_IS_BOX(status_child)) {
            gtk_box_append(GTK_BOX(status_child), navigation_box);
        }
    }

    LOG_INFO("Botones de navegación creados para página 3");
}

// Función para ir a la página anterior
gboolean page3_go_to_previous_page(Page3Data *data)
{
    if (!data) return FALSE;

    LOG_INFO("Regresando a página anterior desde página 3");

    // Ir a la página anterior en el carousel (page2, índice 1)
    if (data->carousel) {
        GtkWidget *page2 = adw_carousel_get_nth_page(data->carousel, 1);
        if (page2) {
            adw_carousel_scroll_to(data->carousel, page2, TRUE);
        } else {
            LOG_ERROR("No se pudo encontrar page2 en el carousel");
        }
    }

    return TRUE;
}

// Función para obtener el modo de particionado (para uso externo)
DiskMode page3_get_partition_mode(void)
{
    if (!g_page3_data) return DISK_MODE_AUTO_PARTITION;

    if (g_page3_data->manual_partition_radio && gtk_check_button_get_active(g_page3_data->manual_partition_radio)) {
        return DISK_MODE_MANUAL_PARTITION;
    }

    return DISK_MODE_AUTO_PARTITION;
}

// Función para refrescar la lista de discos (para uso externo)
void page3_refresh_disk_list(void)
{
    if (!g_disk_manager) return;
    disk_manager_refresh(g_disk_manager);
    
    // Auto-seleccionar siempre la opción 0 después del refresh
    page3_auto_select_disk_option_1();
}

// Estructura para pasar datos al callback de timeout
typedef struct {
    int retry_count;
    int max_retries;
} AutoSelectData;

// Callback para auto-selección con timeout
static gboolean page3_auto_select_timeout_callback(gpointer user_data)
{
    AutoSelectData *data = (AutoSelectData *)user_data;
    
    if (!g_page3_data || !g_page3_data->disk_combo || !g_disk_manager) {
        LOG_WARNING("Auto-selección fallida: datos no inicializados (intento %d/%d)", 
                   data->retry_count + 1, data->max_retries);
        data->retry_count++;
        
        if (data->retry_count >= data->max_retries) {
            g_free(data);
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }

    // Obtener el número total de opciones disponibles
    GtkStringList *model = GTK_STRING_LIST(adw_combo_row_get_model(g_page3_data->disk_combo));
    if (!model) {
        LOG_WARNING("Auto-selección fallida: modelo no encontrado (intento %d/%d)", 
                   data->retry_count + 1, data->max_retries);
        data->retry_count++;
        
        if (data->retry_count >= data->max_retries) {
            g_free(data);
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }

    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(model));
    
    // Si no hay discos, continuar esperando
    if (n_items == 0) {
        LOG_INFO("Esperando que se carguen los discos (intento %d/%d)", 
                data->retry_count + 1, data->max_retries);
        data->retry_count++;
        
        if (data->retry_count >= data->max_retries) {
            LOG_WARNING("Timeout: no se encontraron discos después de %d intentos", data->max_retries);
            g_free(data);
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }
    
    // Seleccionar la opción 0 (índice 0, que es la primera opción)
    // set_selected solo emite notify::selected si el índice cambia. Si ya
    // estaba en 0 hay que invocar el callback a mano; si no, hacerlo otra vez
    // duplicaría todo el refresco (escritura de variables.sh + particiones).
    gboolean already_selected =
        adw_combo_row_get_selected(g_page3_data->disk_combo) == 0;
    adw_combo_row_set_selected(g_page3_data->disk_combo, 0);

    const gchar *selected_disk_path = NULL;
    if (g_disk_manager) {
        if (already_selected && !disk_manager_get_selected_disk(g_disk_manager))
            on_disk_manager_selection_changed(G_OBJECT(g_page3_data->disk_combo), NULL, g_disk_manager);
        selected_disk_path = disk_manager_get_selected_disk(g_disk_manager);
    }
    
    if (!selected_disk_path) {
        LOG_WARNING("No se puede obtener el path del disco después de la selección (intento %d/%d)", 
                   data->retry_count + 1, data->max_retries);
        data->retry_count++;
        
        if (data->retry_count >= data->max_retries) {
            g_free(data);
            return G_SOURCE_REMOVE;
        }
        return G_SOURCE_CONTINUE;
    }
    
    LOG_INFO("Opción 0 del disk_combo seleccionada automáticamente: %s", selected_disk_path);
    LOG_INFO("Total de discos disponibles: %u", n_items);
    
    // Obtener el texto de la opción seleccionada para logging (texto formateado)
    const gchar *selected_option = gtk_string_list_get_string(model, 0);
    if (selected_option) {
        LOG_INFO("Texto mostrado: %s", selected_option);
    }
    
    g_free(data);
    return G_SOURCE_REMOVE;
}

// Función para seleccionar automáticamente la opción 0 del disk_combo
void page3_auto_select_disk_option_1(void)
{
    // Crear datos para el callback de timeout
    AutoSelectData *data = g_malloc0(sizeof(AutoSelectData));
    data->retry_count = 0;
    data->max_retries = 10; // Máximo 10 intentos (2 segundos total)
    
    // Programar el callback con un pequeño delay para asegurar que la lista esté poblada
    g_timeout_add(200, page3_auto_select_timeout_callback, data); // 200ms de delay inicial
    
    LOG_INFO("Auto-selección de disco programada con timeout de 200ms");
}

// Función para verificar si la configuración es válida
gboolean page3_is_configuration_valid(void)
{
    if (!g_page3_data) return FALSE;
    return page3_validate_selection(g_page3_data);
}

// Callback para el botón de siguiente (si se necesita integración externa)
// static void on_page3_next_button_clicked(GtkButton *button, gpointer user_data)
// {
//     Page3Data *data = (Page3Data *)user_data;
//
//     if (page3_go_to_next_page(data)) {
//         LOG_INFO("Avanzando desde página 3");
//
//         // Aquí se podría emitir una señal o llamar a una función del carousel
//         // para avanzar a la siguiente página
//
//         // Por ejemplo:
//         // carousel_manager_go_to_next_page();
//     }
// }

// Funciones de callback que pueden ser conectadas externamente

void on_page3_disk_selection_changed(AdwComboRow *combo, GParamSpec *param, gpointer user_data)
{
    // Este callback ya se maneja en disk_manager.c
    // Se incluye aquí por compatibilidad si se necesita lógica adicional

    Page3Data *data = (Page3Data *)user_data;
    if (!data || !g_disk_manager) return;

    const char *selected_disk = disk_manager_get_selected_disk(g_disk_manager);
    if (selected_disk) {
        LOG_INFO("Disco seleccionado en página 3: %s", selected_disk);

    }
}

void on_page3_partition_mode_changed(GtkCheckButton *button, gpointer user_data)
{
    LOG_INFO("=== on_page3_partition_mode_changed INICIADO ===");

    Page3Data *data = (Page3Data *)user_data;
    if (!data) {
        LOG_ERROR("on_page3_partition_mode_changed: data es NULL");
        return;
    }

    if (!g_disk_manager) {
        LOG_ERROR("on_page3_partition_mode_changed: g_disk_manager es NULL");
        return;
    }

    // Determinar el modo de particionado actual
    gboolean is_manual = gtk_check_button_get_active(data->manual_partition_radio);
    gboolean is_auto = gtk_check_button_get_active(data->auto_partition_radio);

    LOG_INFO("Estados de radio buttons: manual=%s, auto=%s",
             is_manual ? "TRUE" : "FALSE",
             is_auto ? "TRUE" : "FALSE");

    // Guardar modo en variables.sh
    const gchar *partition_mode = is_manual ? "manual" : "auto";

    LOG_INFO("Modo de particionado determinado: %s", partition_mode);

    // Guardar en variables.sh
    LOG_INFO("Guardando modo de particionado en variables.sh...");
    page3_save_partition_mode(partition_mode);

    // Habilitar/deshabilitar botón de configurar particiones según el modo
    if (data->configure_partitions_button) {
        gtk_widget_set_sensitive(GTK_WIDGET(data->configure_partitions_button), is_manual);
        LOG_INFO("Botón configurar particiones %s", is_manual ? "ACTIVADO" : "DESACTIVADO");
    } else {
        LOG_WARNING("configure_partitions_button es NULL");
    }

    // Habilitar configure_disk_button solo cuando "Borra el disco" (auto) está seleccionado
    if (data->configure_disk_button) {
        gtk_widget_set_sensitive(GTK_WIDGET(data->configure_disk_button), is_auto);
    }

    // Habilitar/deshabilitar botón siguiente según el modo
    LOG_INFO("Actualizando sensibilidad del botón siguiente...");
    page3_update_next_button_sensitivity(data, is_manual);

    LOG_INFO("Modo de particionado cambiado a: %s", partition_mode);
    LOG_INFO("=== on_page3_partition_mode_changed FINALIZADO ===");
}

void on_page3_refresh_clicked(GtkButton *button, gpointer user_data)
{
    LOG_INFO("Actualizando lista de discos desde página 3");
    page3_refresh_disk_list();
}

// Callback para el botón de siguiente
void on_page3_next_button_clicked(GtkButton *button, gpointer user_data)
{
    Page3Data *data = (Page3Data *)user_data;

    if (page3_go_to_next_page(data)) {
        LOG_INFO("Navegación exitosa desde página 3");
    } else {
        LOG_WARNING("No se pudo navegar desde página 3");
    }
}

// Callback para el botón atrás
void on_page3_back_button_clicked(GtkButton *button, gpointer user_data)
{
    Page3Data *data = (Page3Data *)user_data;

    if (page3_go_to_previous_page(data)) {
        LOG_INFO("Navegación hacia atrás exitosa desde página 3");
    } else {
        LOG_WARNING("No se pudo navegar hacia atrás desde página 3");
    }
}

#define PAGE3_MANUAL_PAGE_TAG "manual_partitions"

// El diseño del editor de particiones cambió: "Siguiente" solo se activa
// si hay una partición raíz
static void on_manual_partitioning_changed(gpointer user_data)
{
    Page3Data *data = (Page3Data *)user_data;
    if (!data) return;

    if (data->manual_partition_radio && gtk_check_button_get_active(data->manual_partition_radio))
        page3_update_next_button_sensitivity(data, TRUE);
}

// Botón de volver del editor: regresar a la selección de disco
static void on_manual_partitioning_back(gpointer user_data)
{
    Page3Data *data = (Page3Data *)user_data;
    if (!data || !data->navigation_view) return;

    adw_navigation_view_pop(data->navigation_view);
}

// Se salió del editor (botón, gesto o tecla Escape): revisar "Siguiente"
static void on_page3_navigation_popped(AdwNavigationView *view, AdwNavigationPage *page, gpointer user_data)
{
    (void)view; (void)page;
    on_manual_partitioning_changed(user_data);
}

// Callback para el botón de configurar particiones: muestra el editor como
// una página del AdwNavigationView
void on_page3_configure_partitions_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    Page3Data *data = (Page3Data *)user_data;
    if (!data || !data->navigation_view) return;

    const char *selected_disk = page3_get_selected_disk();
    if (!selected_disk) {
        LOG_WARNING("No hay disco seleccionado para el particionado manual");
        return;
    }

    GtkWidget *editor = partition_manual_get_editor(selected_disk,
                                                    on_manual_partitioning_changed,
                                                    on_manual_partitioning_back,
                                                    data);
    if (!editor) return;

    if (!data->manual_page) {
        // La página se crea una vez y se queda registrada en la vista
        data->manual_page = adw_navigation_page_new_with_tag(
            editor, i18n_t("Particionado Manual"), PAGE3_MANUAL_PAGE_TAG);
        adw_navigation_view_add(data->navigation_view, data->manual_page);
        g_signal_connect(data->navigation_view, "popped",
                         G_CALLBACK(on_page3_navigation_popped), data);
    } else if (adw_navigation_page_get_child(data->manual_page) != editor) {
        // Editor nuevo (cambió el disco): sustituye al anterior, que se libera
        adw_navigation_page_set_child(data->manual_page, editor);
    }

    adw_navigation_view_push_by_tag(data->navigation_view, PAGE3_MANUAL_PAGE_TAG);
    on_manual_partitioning_changed(data);
}



















// Función callback para cuando cambia el disco seleccionado
void page3_on_disk_changed(const gchar *disk_path)
{
    if (!g_page3_data) return;

    LOG_INFO("Disco cambiado en page3: %s", disk_path ? disk_path : "NULL");

    // El diseño manual se hizo para el disco anterior: ya no es válido.
    // Si el editor está a la vista, volver a la selección de disco y soltarlo.
    if (g_page3_data->manual_page && g_page3_data->navigation_view) {
        adw_navigation_view_pop_to_tag(g_page3_data->navigation_view, "disk_selection");
        adw_navigation_page_set_child(g_page3_data->manual_page, NULL);
    }
    partition_manual_reset();

    if (g_page3_data->manual_partition_radio &&
        gtk_check_button_get_active(g_page3_data->manual_partition_radio))
        page3_update_next_button_sensitivity(g_page3_data, TRUE);
}











// Función para guardar el modo de particionado en variables.sh
static void apply_partition_mode(GString *content, gpointer user_data)
{
    vars_upsert(content, "PARTITION_MODE", (const gchar *)user_data);
}

void page3_save_partition_mode(const gchar *partition_mode)
{
    if (!partition_mode) return;
    LOG_INFO("Guardando PARTITION_MODE: %s", partition_mode);
    if (!vars_update(apply_partition_mode, (gpointer)partition_mode))
        LOG_WARNING("No se pudo guardar PARTITION_MODE");
    else
        LOG_INFO("Variable PARTITION_MODE guardada exitosamente: %s", partition_mode);
}

void page3_update_next_button_sensitivity(Page3Data *data, gboolean is_manual_mode)
{
    if (!data) {
        LOG_ERROR("page3_update_next_button_sensitivity: data es NULL");
        return;
    }

    if (!data->revealer) {
        LOG_ERROR("page3_update_next_button_sensitivity: revealer es NULL");
        return;
    }

    LOG_INFO("Buscando botón siguiente en revealer para modo: %s", is_manual_mode ? "manual" : "automático");

    // Buscar el botón siguiente en el revealer
    GtkWidget *next_button = NULL;

    // El botón siguiente debería estar en el revealer
    GtkWidget *revealer_child = gtk_revealer_get_child(data->revealer);
    if (revealer_child) {
        LOG_INFO("Revealer tiene hijo, buscando botón siguiente recursivamente...");
        // Buscar recursivamente el botón siguiente
        next_button = page3_find_next_button_recursive(revealer_child);
    } else {
        LOG_WARNING("El revealer no tiene hijo");
    }

    if (next_button) {
        LOG_INFO("Botón siguiente encontrado exitosamente");
        if (is_manual_mode) {
            // En modo manual, el botón solo se activa si el diseño del editor
            // tiene una partición raíz («/»)
            gboolean configured = partition_manual_is_configured();
            gtk_widget_set_sensitive(next_button, configured);
            LOG_INFO("Botón siguiente %s (modo manual, partición raíz: %s)",
                     configured ? "activado" : "desactivado",
                     configured ? "sí" : "no");
        } else {
            // En modo automático, activar el botón
            gtk_widget_set_sensitive(next_button, TRUE);
            LOG_INFO("Botón siguiente activado (modo automático)");
        }
    } else {
        LOG_WARNING("No se pudo encontrar el botón siguiente en el revealer");

        // Como alternativa, intentar buscar en el carousel
        if (data->carousel) {
            GtkWidget *carousel_parent = gtk_widget_get_parent(GTK_WIDGET(data->carousel));
            if (carousel_parent) {
                LOG_INFO("Buscando botón siguiente en el padre del carousel como alternativa...");
                next_button = page3_find_next_button_recursive(carousel_parent);
                if (next_button) {
                    LOG_INFO("Botón siguiente encontrado en el padre del carousel");
                    gtk_widget_set_sensitive(next_button, !is_manual_mode);
                }
            }
        }
    }
}

// Función auxiliar para buscar el botón siguiente recursivamente
GtkWidget* page3_find_next_button_recursive(GtkWidget *widget)
{
    if (!widget) return NULL;

    // Si es un botón, verificar si es el botón siguiente
    if (GTK_IS_BUTTON(widget)) {
        const gchar *label = gtk_button_get_label(GTK_BUTTON(widget));
        const gchar *widget_name = gtk_widget_get_name(widget);

        LOG_INFO("Botón encontrado - Label: '%s', Name: '%s'",
                 label ? label : "NULL",
                 widget_name ? widget_name : "NULL");

        // Verificar por nombre del widget (método principal, independiente del idioma)
        if (widget_name && g_strcmp0(widget_name, "next_button") == 0) {
            LOG_INFO("¡Botón siguiente encontrado por nombre! Name: '%s'", widget_name);
            return widget;
        }

        // Fallback: verificar por label en español, inglés y ruso
        if (label && (g_strcmp0(label, "Siguiente") == 0 ||
                      g_strcmp0(label, "Next") == 0 ||
                      g_strcmp0(label, "Далее") == 0)) {
            LOG_INFO("¡Botón siguiente encontrado por label! Label: '%s'", label);
            return widget;
        }
    }

    // Buscar en los hijos
    GtkWidget *child = gtk_widget_get_first_child(widget);
    while (child) {
        GtkWidget *result = page3_find_next_button_recursive(child);
        if (result) return result;
        child = gtk_widget_get_next_sibling(child);
    }

    return NULL;
}

// Función para cargar el modo de particionado desde variables.sh
void page3_load_partition_mode(Page3Data *data)
{
    if (!data) {
        LOG_ERROR("page3_load_partition_mode: data es NULL");
        return;
    }

    // Leer solo PARTITION_MODE. (Antes se volcaba el archivo entero al log,
    // contraseñas incluidas.)
    gchar *mode_value = vars_get("PARTITION_MODE");
    gboolean is_manual = g_strcmp0(mode_value, "manual") == 0;

    if (is_manual)
        gtk_check_button_set_active(data->manual_partition_radio, TRUE);
    else
        gtk_check_button_set_active(data->auto_partition_radio, TRUE);

    if (mode_value)
        page3_update_next_button_sensitivity(data, is_manual);

    LOG_INFO("Modo de particionado cargado: %s", is_manual ? "manual" : "auto");
    g_free(mode_value);

}


// Callback para el botón de configurar disco (abre window_disk)
void on_page3_configure_disk_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    Page3Data *data = user_data;
    if (!data || !data->window_disk) return;

    GtkWindow *parent = GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(data->configure_disk_button)));
    window_disk_show(data->window_disk, parent);
}

// ============================================================================
// FUNCIONES PARA DETECTAR INFORMACIÓN DEL DISCO
// ============================================================================



void page3_update_language(void)
{
    if (!g_page3_data) return;

    // Editor de particionado manual y título de su página
    partition_manual_update_language();
    if (g_page3_data->manual_page)
        adw_navigation_page_set_title(g_page3_data->manual_page, i18n_t("Particionado Manual"));

    // Página principal: status page
    if (g_page3_data->status_page) {
        adw_status_page_set_title(g_page3_data->status_page,
            i18n_t("Seleccionar Disco"));
        adw_status_page_set_description(g_page3_data->status_page,
            i18n_t("Selecciona un disco de la lista de dispositivos disponibles"));
    }

    // Grupo lista de discos
    if (g_page3_data->group_disco_lista)
        adw_preferences_group_set_title(g_page3_data->group_disco_lista,
            i18n_t("Lista de Discos:"));

    // Combo de dispositivos
    if (g_page3_data->disk_combo)
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g_page3_data->disk_combo),
            i18n_t("Dispositivo"));

    // Grupo opciones de particionado
    if (g_page3_data->group_opciones)
        adw_preferences_group_set_title(g_page3_data->group_opciones,
            i18n_t("Elige una opción"));

    // Fila: borrar e instalar
    if (g_page3_data->auto_partition_row) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g_page3_data->auto_partition_row),
            i18n_t("Borra el disco e Instala Arch Linux"));
        adw_action_row_set_subtitle(g_page3_data->auto_partition_row,
            i18n_t("Eliminará todos los datos del disco seleccionado"));
    }

    // Fila: particionado manual
    if (g_page3_data->manual_partition_row) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(g_page3_data->manual_partition_row),
            i18n_t("Particionado Manual"));
        adw_action_row_set_subtitle(g_page3_data->manual_partition_row,
            i18n_t("Puede crear y asignar montajes para instalar Arch Linux"));
    }
}
