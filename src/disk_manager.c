#include "disk_manager.h"
#include "variables_utils.h"
#include "page3.h"
#include "config.h"
#include <string.h>

// Función para liberar memoria de DiskInfo
void
disk_info_free(DiskInfo *disk_info)
{
    if (disk_info) {
        g_free(disk_info->device_path);
        g_free(disk_info->display_text);
        g_free(disk_info);
    }
}

// Función para determinar si es un dispositivo principal (no partición)
gboolean
disk_manager_is_main_device(const gchar *device_name)
{
    if (!device_name)
        return FALSE;

    gsize len = strlen(device_name);
    if (len == 0)
        return FALSE;

    // Excluir dispositivos ópticos (CD/DVD/BD-ROM): sr0, sr1, etc.
    if (g_str_has_prefix(device_name, "sr")) {
        return FALSE;
    }

    // Excluir dispositivos de loop: loop0, loop1, etc.
    if (g_str_has_prefix(device_name, "loop")) {
        return FALSE;
    }

    // Excluir dispositivos de red: ram0, ram1, etc.
    if (g_str_has_prefix(device_name, "ram")) {
        return FALSE;
    }

    // Excluir dispositivos de memoria: zram0, zram1, etc.
    if (g_str_has_prefix(device_name, "zram")) {
        return FALSE;
    }

    // Para dispositivos SATA/SCSI particiones (sda1, sdb2, etc.)
    if (len >= 3 && g_str_has_prefix(device_name, "sd") && g_ascii_isdigit(device_name[len-1])) {
        return FALSE;
    }

    // Para dispositivos VirtIO particiones (vda1, vdb2, etc.)
    if (len >= 4 && g_str_has_prefix(device_name, "vd") && g_ascii_isdigit(device_name[len-1])) {
        return FALSE;
    }

    // Para dispositivos IDE particiones (hda1, hdb2, etc.)
    if (len >= 4 && g_str_has_prefix(device_name, "hd") && g_ascii_isdigit(device_name[len-1])) {
        return FALSE;
    }

    // Para dispositivos NVMe particiones (nvme0n1p1, etc.)
    if (strstr(device_name, "p") && g_ascii_isdigit(device_name[len-1])) {
        return FALSE;
    }

    // Para dispositivos MMC particiones (mmcblk0p1, etc.)
    if (strstr(device_name, "p") && g_str_has_prefix(device_name, "mmcblk")) {
        return FALSE;
    }

    // Solo aceptar discos principales comunes
    if (g_str_has_prefix(device_name, "sd") ||     // SATA/SCSI: sda, sdb, etc.
        g_str_has_prefix(device_name, "hd") ||     // IDE: hda, hdb, etc.
        g_str_has_prefix(device_name, "nvme") ||   // NVMe: nvme0n1, nvme1n1, etc.
        g_str_has_prefix(device_name, "mmcblk") || // MMC: mmcblk0, mmcblk1, etc.
        g_str_has_prefix(device_name, "vd")) {     // VirtIO: vda, vdb, etc.
        return TRUE;
    }

    return FALSE;
}



// Crear nuevo DiskManager
DiskManager*
disk_manager_new(void)
{
    DiskManager *manager = g_malloc0(sizeof(DiskManager));

    // Inicializar variables
    manager->selected_disk_path = NULL;

    return manager;
}

// Liberar memoria del DiskManager
void
disk_manager_free(DiskManager *manager)
{
    if (!manager) return;

    // Limpiar objetos GObject
    g_clear_object(&manager->udisks_client);
    g_clear_object(&manager->disk_store);
    g_clear_object(&manager->disk_paths);

    // Liberar strings
    g_free(manager->selected_disk_path);

    // Liberar la estructura
    g_free(manager);

    LOG_INFO("DiskManager liberado correctamente");
}

// Configurar UDisks2
gboolean
disk_manager_setup_udisks(DiskManager *manager)
{
    if (!manager) return FALSE;

    GError *error = NULL;

    // Crear cliente UDisks2
    manager->udisks_client = udisks_client_new_sync(NULL, &error);
    if (error) {
        LOG_ERROR("No se pudo crear el cliente UDisks2: %s", error->message);
        g_error_free(error);
        return FALSE;
    }

    LOG_INFO("Cliente UDisks2 inicializado correctamente");
    return TRUE;
}

// Inicializar widgets del DiskManager
gboolean
disk_manager_init(DiskManager *manager, GtkBuilder *builder)
{
    if (!manager || !builder) {
        LOG_ERROR("Parámetros inválidos para inicializar DiskManager");
        return FALSE;
    }

    // Obtener widgets del builder
    manager->disk_combo = ADW_COMBO_ROW(gtk_builder_get_object(builder, "disk_combo"));
    manager->refresh_button = GTK_BUTTON(gtk_builder_get_object(builder, "refresh_button"));

    // Verificar que se obtuvieron los widgets
    if (!manager->disk_combo) {
        LOG_ERROR("No se pudo obtener disk_combo del builder");
        return FALSE;
    }

    // Crear modelos de datos
    manager->disk_store = gtk_string_list_new(NULL);
    manager->disk_paths = gtk_string_list_new(NULL);

    // Configurar el combo row
    adw_combo_row_set_model(manager->disk_combo, G_LIST_MODEL(manager->disk_store));

    // Configurar propiedades del combo
    g_object_set(manager->disk_combo,
                 "title", "Disco seleccionado",
                 NULL);

    // Conectar señales
    g_signal_connect(manager->disk_combo, "notify::selected",
                     G_CALLBACK(on_disk_manager_selection_changed), manager);

    if (manager->refresh_button) {
        g_signal_connect(manager->refresh_button, "clicked",
                         G_CALLBACK(on_disk_manager_refresh_clicked), manager);
    }

    // Configurar UDisks2
    if (!disk_manager_setup_udisks(manager)) {
        LOG_WARNING("UDisks2 no disponible, funcionalidad limitada");
    }

    // Cargar configuración guardada primero
    disk_manager_load_from_variables(manager);

    // Poblar lista inicial
    disk_manager_populate_list(manager);

    LOG_INFO("DiskManager inicializado correctamente");
    return TRUE;
}

// Tamaño en unidades decimales, como lo anuncia el fabricante:
// 240057409536 bytes -> "240 GB"; 2000398934016 bytes -> "2 TB".
static gchar *
disk_manager_format_decimal_size(guint64 bytes)
{
    gdouble gb = bytes / 1e9;

    if (gb < 1000.0)
        return g_strdup_printf("%.0f GB", gb);

    gdouble tb = gb / 1000.0;
    gdouble nearest = (gdouble)(guint64)(tb + 0.5);
    gdouble diff = tb - nearest;
    if (diff < 0) diff = -diff;

    // "2 TB" si es prácticamente un número entero; si no, un decimal
    return (diff < 0.05) ? g_strdup_printf("%.0f TB", nearest)
                         : g_strdup_printf("%.1f TB", tb);
}

// Función para poblar la lista de discos
void
disk_manager_populate_list(DiskManager *manager)
{
    if (!manager) return;

    GList *objects, *l;
    UDisksObject *object;
    UDisksBlock *block;

    // Limpiar listas actuales
    guint n_items = g_list_model_get_n_items(G_LIST_MODEL(manager->disk_store));
    if (n_items > 0) {
        gtk_string_list_splice(manager->disk_store, 0, n_items, NULL);
    }

    n_items = g_list_model_get_n_items(G_LIST_MODEL(manager->disk_paths));
    if (n_items > 0) {
        gtk_string_list_splice(manager->disk_paths, 0, n_items, NULL);
    }

    if (!manager->udisks_client) {
        LOG_WARNING("Cliente UDisks2 no disponible");
        return;
    }

    LOG_INFO("Escaneando dispositivos de almacenamiento...");

    // Obtener todos los objetos de UDisks2
    objects = g_dbus_object_manager_get_objects(udisks_client_get_object_manager(manager->udisks_client));

    int disk_count = 0;
    for (l = objects; l != NULL; l = l->next) {
        object = UDISKS_OBJECT(l->data);
        block = udisks_object_peek_block(object);

        if (block != NULL) {
            const gchar *device_path = udisks_block_get_device(block);
            guint64 size = udisks_block_get_size(block);

            // Solo mostrar dispositivos principales (no particiones)
            if (device_path && size > 0) {
                gchar *device_name = g_path_get_basename(device_path);
                gboolean is_main = disk_manager_is_main_device(device_name);
                g_free(device_name);

                if (is_main) {
                    // Descripción para mostrar: "/dev/sda - 240 GB". Se usan
                    // unidades decimales (1 GB = 1000^3 bytes), las mismas de
                    // la etiqueta del fabricante. Es solo texto: los tamaños
                    // que se guardan para la instalación van siempre en MiB.
                    gchar *size_text = disk_manager_format_decimal_size(size);
                    gchar *display_text = g_strdup_printf("%s - %s", device_path, size_text);
                    g_free(size_text);

                    gtk_string_list_append(manager->disk_store, display_text);
                    gtk_string_list_append(manager->disk_paths, device_path);

                    disk_count++;
                    LOG_INFO("Disco encontrado: %s", display_text);

                    g_free(display_text);
                }
            }
        }
    }

    g_list_free_full(objects, g_object_unref);

    LOG_INFO("Escaneo completo: %d discos encontrados", disk_count);

    // Seleccionar automáticamente el primer disco si hay discos disponibles y no hay uno previamente seleccionado
    if (disk_count > 0) {
        gboolean disk_found = FALSE;

        // Si hay un disco previamente seleccionado, intentar encontrarlo en la lista
        if (manager->selected_disk_path) {
            for (guint i = 0; i < (guint)disk_count; i++) {
                const gchar *disk_path = gtk_string_list_get_string(manager->disk_paths, i);
                if (disk_path && g_strcmp0(disk_path, manager->selected_disk_path) == 0) {
                    adw_combo_row_set_selected(manager->disk_combo, i);
                    LOG_INFO("Disco previamente seleccionado encontrado: %s (índice %u)", disk_path, i);



                    disk_found = TRUE;
                    break;
                }
            }
        }

        // Si no se encontró un disco previamente seleccionado, seleccionar el primero
        if (!disk_found) {
            adw_combo_row_set_selected(manager->disk_combo, 0);
            LOG_INFO("Primer disco seleccionado automáticamente (índice 0)");

            // Ejecutar manualmente la lógica de selección ya que la señal puede no dispararse
            const gchar *first_disk_path = gtk_string_list_get_string(manager->disk_paths, 0);
            if (first_disk_path) {
                // Actualizar disco seleccionado
                g_free(manager->selected_disk_path);
                manager->selected_disk_path = g_strdup(first_disk_path);

                LOG_INFO("Disco seleccionado automáticamente: %s", first_disk_path);



                // Guardar la selección en variables.sh
                disk_manager_save_to_variables(manager);
            }
        }
    }
}

// Función para refrescar la lista
void
disk_manager_refresh(DiskManager *manager)
{
    if (!manager) return;

    LOG_INFO("Actualizando lista de discos...");

    // Repoblar con el handler bloqueado: vaciar la lista cambia la selección
    // y, sin bloquear, se perdería el disco elegido y se reescribiría
    // variables.sh varias veces.
    gchar *previous = g_strdup(manager->selected_disk_path);

    g_signal_handlers_block_by_func(manager->disk_combo,
                                    on_disk_manager_selection_changed, manager);
    disk_manager_populate_list(manager);

    // Si ya no queda ningún disco, limpiar la selección guardada
    if (g_list_model_get_n_items(G_LIST_MODEL(manager->disk_paths)) == 0 &&
        manager->selected_disk_path) {
        g_clear_pointer(&manager->selected_disk_path, g_free);
        disk_manager_save_to_variables(manager);
    }
    g_signal_handlers_unblock_by_func(manager->disk_combo,
                                      on_disk_manager_selection_changed, manager);

    if (g_strcmp0(previous, manager->selected_disk_path) != 0) {
        // El disco anterior desapareció: avisar del nuevo (o de ninguno)
        page3_on_disk_changed(manager->selected_disk_path);
    }
    g_free(previous);
}

// Obtener disco seleccionado
const gchar*
disk_manager_get_selected_disk(DiskManager *manager)
{
    if (!manager) return NULL;
    return manager->selected_disk_path;
}

// Función para establecer el disco seleccionado
void
disk_manager_set_selected_disk(DiskManager *manager, const gchar *disk_path)
{
    if (!manager) return;
    
    // Actualizar disco seleccionado
    g_free(manager->selected_disk_path);
    manager->selected_disk_path = g_strdup(disk_path);
    
    LOG_INFO("Disco seleccionado programáticamente: %s", disk_path);
}

// Callback para cuando se selecciona un disco
void
on_disk_manager_selection_changed(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    DiskManager *manager = (DiskManager *)user_data;
    AdwComboRow *combo = ADW_COMBO_ROW(object);

    if (!manager || !combo) return;

    guint selected = adw_combo_row_get_selected(combo);

    if (selected != GTK_INVALID_LIST_POSITION) {
        const gchar *device_path = gtk_string_list_get_string(manager->disk_paths, selected);
        if (device_path) {
            // Actualizar disco seleccionado
            g_free(manager->selected_disk_path);
            manager->selected_disk_path = g_strdup(device_path);

            LOG_INFO("Disco seleccionado: %s", device_path);



            // Guardar la selección en variables.sh
            disk_manager_save_to_variables(manager);

            // Notificar cambio de disco a page3
            page3_on_disk_changed(device_path);
        }
    } else {
        // Si no hay selección, limpiar
        g_free(manager->selected_disk_path);
        manager->selected_disk_path = NULL;


        // Guardar el estado vacío en variables.sh
        disk_manager_save_to_variables(manager);

        // Notificar limpieza de disco a page3
        page3_on_disk_changed(NULL);
    }
}

// Callback para el botón de actualizar
void
on_disk_manager_refresh_clicked(GtkButton *button, gpointer user_data)
{
    DiskManager *manager = (DiskManager *)user_data;

    if (!manager) return;

    disk_manager_refresh(manager);

    LOG_INFO("Lista de discos actualizada manualmente");
}

// Función para guardar la variable del disco seleccionado al archivo variables.sh
// Función para guardar la variable del disco seleccionado al archivo variables.sh
static void apply_selected_disk(GString *content, gpointer user_data)
{
    DiskManager *manager = (DiskManager *)user_data;
    vars_upsert(content, "SELECTED_DISK",
                manager->selected_disk_path ? manager->selected_disk_path : "");
}

gboolean
disk_manager_save_to_variables(DiskManager *manager)
{
    if (!manager) return FALSE;
    if (!vars_update(apply_selected_disk, manager)) {
        LOG_WARNING("No se pudo guardar SELECTED_DISK en variables.sh");
        return FALSE;
    }
    LOG_INFO("Variable SELECTED_DISK guardada exitosamente");
    return TRUE;
}

gboolean
disk_manager_load_from_variables(DiskManager *manager)
{
    if (!manager) return FALSE;

    gchar *value = vars_get("SELECTED_DISK");
    if (!value) {
        LOG_INFO("SELECTED_DISK no definido, usando valores por defecto");
        return FALSE;
    }

    // Solo cargar si el valor no está vacío. La sincronización con el
    // ComboRow se hace en disk_manager_populate_list().
    if (*value) {
        g_free(manager->selected_disk_path);
        manager->selected_disk_path = value;
        LOG_INFO("Disco cargado desde variables: %s", value);
    } else {
        g_free(value);
    }
    return TRUE;
}
