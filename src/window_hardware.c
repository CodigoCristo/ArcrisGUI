#include "window_hardware.h"
#include "config.h"
#include "variables_utils.h"
#include "i18n.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>

// Variable global para la instancia
static WindowHardwareData *g_hardware_instance = NULL;

// TRUE mientras la aplicación (no el usuario) cambia la selección de los combos
static gboolean g_hardware_suppress_changes = FALSE;

// TRUE cuando el usuario ha elegido a mano el driver de video en esta sesión:
// a partir de ahí la selección automática deja de cambiarlo.
static gboolean g_video_driver_user_chosen = FALSE;
static gboolean g_wifi_driver_user_chosen = FALSE;
static gboolean g_bluetooth_driver_user_chosen = FALSE;

static void hardware_apply_drivers_to_ui(WindowHardwareData *data);

// Using LOG macros from config.h

WindowHardwareData* window_hardware_new(void)
{
    WindowHardwareData *data = g_new0(WindowHardwareData, 1);
    if (!data) {
        LOG_ERROR("No se pudo asignar memoria para WindowHardwareData");
        return NULL;
    }

    // Inicializar valores por defecto
    data->current_video_driver = VIDEO_DRIVER_OPEN_SOURCE;
    data->current_audio_driver = AUDIO_DRIVER_ALSA;
    data->current_wifi_driver = WIFI_DRIVER_NONE;
    data->current_bluetooth_driver = BLUETOOTH_DRIVER_NONE;
    data->is_initialized = FALSE;
    data->hardware_info = NULL;

    LOG_INFO("Nueva instancia de WindowHardwareData creada");
    return data;
}

void window_hardware_init(WindowHardwareData *data)
{
    if (!data) {
        LOG_ERROR("WindowHardwareData es NULL en init");
        return;
    }

    // Cargar el builder desde recursos
    data->builder = gtk_builder_new_from_resource("/org/gtk/arcris/window_hardware.ui");
    if (!data->builder) {
        LOG_ERROR("No se pudo cargar el builder de window_hardware.ui");
        return;
    }

    // Cargar widgets desde el builder
    window_hardware_load_widgets_from_builder(data);

    // Configurar widgets
    window_hardware_setup_widgets(data);

    // Conectar señales
    window_hardware_connect_signals(data);

    // Detectar hardware
    data->hardware_info = window_hardware_detect_hardware();

    // Actualizar descripciones con información de hardware
    window_hardware_update_hardware_descriptions(data);

    // Cargar configuración desde variables
    window_hardware_load_from_variables(data);



    data->is_initialized = TRUE;

    // Aplicar idioma actual
    window_hardware_update_language(data);

    LOG_INFO("WindowHardwareData inicializada correctamente");
}

void window_hardware_load_widgets_from_builder(WindowHardwareData *data)
{
    if (!data || !data->builder) return;

    // Obtener la ventana principal
    data->window = GTK_WINDOW(gtk_builder_get_object(data->builder, "HardwareListWindow"));
    if (!data->window) {
        LOG_WARNING("No se pudo obtener la ventana principal");
    }

    // Obtener botones
    data->close_button = GTK_BUTTON(gtk_builder_get_object(data->builder, "close_button"));
    data->save_button = GTK_BUTTON(gtk_builder_get_object(data->builder, "save_button"));
    data->window_title = ADW_WINDOW_TITLE(gtk_builder_get_object(data->builder, "hardware_window_title"));

    // Obtener grupos
    data->video_group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(data->builder, "video_group"));
    data->audio_group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(data->builder, "audio_group"));
    data->network_group = ADW_PREFERENCES_GROUP(gtk_builder_get_object(data->builder, "network_group"));

    // Obtener combo rows
    data->driver_video_combo = ADW_COMBO_ROW(gtk_builder_get_object(data->builder, "driver_video_combo"));
    data->driver_sonido_combo = ADW_COMBO_ROW(gtk_builder_get_object(data->builder, "driver_sonido_combo"));
    data->driver_wifi_combo = ADW_COMBO_ROW(gtk_builder_get_object(data->builder, "driver_wifi_combo"));
    data->driver_bluetooth_combo = ADW_COMBO_ROW(gtk_builder_get_object(data->builder, "driver_bluetooth_combo"));

    // Verificar que se obtuvieron correctamente
    if (!data->close_button) LOG_WARNING("No se pudo obtener close_button");
    if (!data->save_button) LOG_WARNING("No se pudo obtener save_button");
    if (!data->driver_video_combo) LOG_WARNING("No se pudo obtener driver_video_combo");
    if (!data->driver_sonido_combo) LOG_WARNING("No se pudo obtener driver_sonido_combo");
    if (!data->driver_wifi_combo) LOG_WARNING("No se pudo obtener driver_wifi_combo");
    if (!data->driver_bluetooth_combo) LOG_WARNING("No se pudo obtener driver_bluetooth_combo");

    LOG_INFO("Widgets cargados desde builder");
}

void window_hardware_setup_widgets(WindowHardwareData *data)
{
    if (!data) return;

    // Configurar la ventana
    if (data->window) {
        gtk_window_set_title(data->window, "Configuración de Hardware");
        gtk_window_set_modal(data->window, TRUE);
        gtk_window_set_resizable(data->window, FALSE);
    }

    LOG_INFO("Widgets configurados");
}

static gboolean on_hardware_close_request(GtkWindow *window, gpointer user_data);

void window_hardware_connect_signals(WindowHardwareData *data)
{
    if (!data) return;

    // Cerrar la ventana desde fuera (Alt+F4, gestor de ventanas) también guarda
    if (data->window)
        g_signal_connect(data->window, "close-request",
                         G_CALLBACK(on_hardware_close_request), data);

    // Conectar señales de botones
    if (data->close_button) {
        g_signal_connect(data->close_button, "clicked",
                        G_CALLBACK(on_hardware_close_button_clicked), data);
        LOG_INFO("Señal del botón cerrar conectada");
    }

    if (data->save_button) {
        g_signal_connect(data->save_button, "clicked",
                        G_CALLBACK(on_hardware_save_button_clicked), data);
        LOG_INFO("Señal del botón guardar conectada");
    }

    // Conectar señales de combo boxes
    if (data->driver_video_combo) {
        g_signal_connect(data->driver_video_combo, "notify::selected",
                        G_CALLBACK(on_video_driver_combo_changed), data);
    }

    if (data->driver_sonido_combo) {
        g_signal_connect(data->driver_sonido_combo, "notify::selected",
                        G_CALLBACK(on_audio_driver_combo_changed), data);
    }

    if (data->driver_wifi_combo) {
        g_signal_connect(data->driver_wifi_combo, "notify::selected",
                        G_CALLBACK(on_wifi_driver_combo_changed), data);
    }

    if (data->driver_bluetooth_combo) {
        g_signal_connect(data->driver_bluetooth_combo, "notify::selected",
                        G_CALLBACK(on_bluetooth_driver_combo_changed), data);
    }

    LOG_INFO("Señales de hardware conectadas");
}

void window_hardware_show(WindowHardwareData *data, GtkWindow *parent)
{
    if (!data || !data->window) {
        LOG_ERROR("No se puede mostrar la ventana - datos inválidos");
        return;
    }

    if (parent) {
        gtk_window_set_transient_for(data->window, parent);
    }

    // Actualizar información de hardware antes de mostrar
    if (data->hardware_info) {
        window_hardware_update_hardware_descriptions(data);
    }



    gtk_window_present(data->window);
    LOG_INFO("Ventana de hardware mostrada");
}

void window_hardware_hide(WindowHardwareData *data)
{
    if (!data || !data->window) return;

    gtk_widget_set_visible(GTK_WIDGET(data->window), FALSE);
    LOG_INFO("Ventana de hardware ocultada");
}

HardwareInfo* window_hardware_detect_hardware(void)
{
    HardwareInfo *info = g_new0(HardwareInfo, 1);
    if (!info) {
        LOG_ERROR("No se pudo asignar memoria para HardwareInfo");
        return NULL;
    }

    // Detectar tarjeta gráfica
    info->graphics_card_name = window_hardware_get_graphics_card_info();

    // Detectar tarjeta de audio
    info->audio_card_name = window_hardware_get_audio_card_info();

    // Detectar wifi
    info->wifi_card_name = window_hardware_get_wifi_card_info();
    info->wifi_detected = (info->wifi_card_name != NULL);

    // Detectar bluetooth
    info->bluetooth_card_name = window_hardware_get_bluetooth_card_info();
    info->bluetooth_detected = (info->bluetooth_card_name != NULL);

    LOG_INFO("Hardware detectado correctamente");
    return info;
}

/* Lee un atributo de sysfs sin espacios finales. NULL si no existe. */
static gchar *hardware_read_sysfs(const gchar *dir, const gchar *attr)
{
    g_autofree gchar *path = g_build_filename(dir, attr, NULL);
    gchar *text = NULL;
    if (!g_file_get_contents(path, &text, NULL, NULL))
        return NULL;
    return g_strstrip(text);
}

/* Un dispositivo PCI: posición ("0000:00:14.3"), fabricante y modelo */
typedef struct {
    gchar *slot;
    guint vendor_id;   /* identificador PCI del fabricante (0x10de = NVIDIA) */
    guint device_id;   /* identificador PCI del modelo */
    gchar *vendor;
    gchar *device;
} HardwarePciDevice;

static void hardware_pci_device_free(gpointer data)
{
    HardwarePciDevice *dev = data;
    g_free(dev->slot);
    g_free(dev->vendor);
    g_free(dev->device);
    g_free(dev);
}

static gint hardware_pci_device_compare(gconstpointer a, gconstpointer b)
{
    const HardwarePciDevice *da = *(HardwarePciDevice * const *)a;
    const HardwarePciDevice *db = *(HardwarePciDevice * const *)b;
    return g_strcmp0(da->slot, db->slot);
}

/* Nombres de todos los dispositivos PCI según lspci, por posición
 * (slot -> "fabricante\tmodelo"). Tabla vacía si lspci no está. */
static GHashTable *hardware_pci_names(void)
{
    GHashTable *names = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    const gchar *argv[] = { "lspci", "-D", "-mm", NULL };
    g_autofree gchar *out = NULL;

    if (!g_spawn_sync(NULL, (gchar **)argv, NULL,
                      G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                      NULL, NULL, &out, NULL, NULL, NULL) || !out)
        return names;

    // Cada línea: 0000:00:14.3 "Clase" "Fabricante" "Modelo" -r11 ...
    g_auto(GStrv) lines = g_strsplit(out, "\n", -1);
    for (gchar **line = lines; *line; line++) {
        g_auto(GStrv) parts = g_strsplit(*line, "\"", -1);
        if (g_strv_length(parts) < 6)
            continue;
        g_hash_table_insert(names, g_strdup(g_strstrip(parts[0])),
                            g_strdup_printf("%s\t%s", parts[3], parts[5]));
    }
    return names;
}

/* Dispositivos PCI cuya clase empieza por alguno de los prefijos dados
 * ("0x03" = pantalla, "0x0403" = audio, "0x0280" = red inalámbrica...),
 * ordenados por posición como los lista lspci. Se detectan leyendo el
 * sistema, así que aparecen aunque lspci falle; en ese caso el modelo es
 * el identificador "8086:a0f0". */
static GPtrArray *hardware_find_pci(const gchar * const *class_prefixes)
{
    GPtrArray *found = g_ptr_array_new_with_free_func(hardware_pci_device_free);
    const gchar *base = "/sys/bus/pci/devices";
    GDir *dir = g_dir_open(base, 0, NULL);
    if (!dir) return found;

    GHashTable *names = hardware_pci_names();
    const gchar *entry;
    while ((entry = g_dir_read_name(dir))) {
        g_autofree gchar *dev_dir = g_build_filename(base, entry, NULL);
        g_autofree gchar *cls = hardware_read_sysfs(dev_dir, "class");
        if (!cls) continue;

        gboolean match = FALSE;
        for (const gchar * const *prefix = class_prefixes; *prefix && !match; prefix++)
            match = g_str_has_prefix(cls, *prefix);
        if (!match) continue;

        HardwarePciDevice *dev = g_new0(HardwarePciDevice, 1);
        dev->slot = g_strdup(entry);
        g_autofree gchar *vendor_id = hardware_read_sysfs(dev_dir, "vendor");
        dev->vendor_id = vendor_id ? (guint)g_ascii_strtoull(vendor_id, NULL, 16) : 0;
        g_autofree gchar *device_id = hardware_read_sysfs(dev_dir, "device");
        dev->device_id = device_id ? (guint)g_ascii_strtoull(device_id, NULL, 16) : 0;

        const gchar *name = g_hash_table_lookup(names, entry);
        if (name) {
            g_auto(GStrv) parts = g_strsplit(name, "\t", 2);
            dev->vendor = g_strdup(parts[0]);
            dev->device = g_strdup(parts[1] ? parts[1] : "");
        } else {
            g_autofree gchar *vendor = hardware_read_sysfs(dev_dir, "vendor");
            g_autofree gchar *device = hardware_read_sysfs(dev_dir, "device");
            dev->vendor = g_strdup("");
            dev->device = g_strdup_printf("%s:%s",
                vendor && g_str_has_prefix(vendor, "0x") ? vendor + 2 : "????",
                device && g_str_has_prefix(device, "0x") ? device + 2 : "????");
        }
        g_ptr_array_add(found, dev);
    }
    g_dir_close(dir);
    g_hash_table_unref(names);

    g_ptr_array_sort(found, hardware_pci_device_compare);
    return found;
}

static gchar *hardware_wireless_interface(void);

/* Las primeras `max_words` palabras de `text` */
static gchar *hardware_first_words(const gchar *text, guint max_words)
{
    g_auto(GStrv) words = g_strsplit(text, " ", -1);
    GString *out = g_string_new(NULL);
    guint used = 0;
    for (gchar **word = words; *word && used < max_words; word++) {
        if (!**word) continue;
        if (out->len) g_string_append_c(out, ' ');
        g_string_append(out, *word);
        used++;
    }
    return g_string_free(out, FALSE);
}


/* ---- Selección automática del driver de video ---------------------------
 *
 * Se decide con la gráfica detectada y el kernel elegido. Si hay varias
 * gráficas (portátiles con Intel + NVIDIA) manda la más potente: NVIDIA,
 * luego AMD, luego Intel, y por último la gráfica emulada de una máquina
 * virtual.
 */

typedef enum {
    GPU_FAMILY_NONE = 0,        /* nada reconocido: driver libre */
    GPU_FAMILY_VIRTUAL,         /* gráfica emulada de máquina virtual */
    GPU_FAMILY_INTEL_OLD,       /* Intel de 2ª/3ª generación: mesa-amber */
    GPU_FAMILY_INTEL,
    GPU_FAMILY_AMD,
    GPU_FAMILY_NVIDIA_NOUVEAU,  /* NVIDIA anterior a la serie 8: solo nouveau */
    GPU_FAMILY_NVIDIA_340,      /* GeForce 8/9/100/200/300 */
    GPU_FAMILY_NVIDIA_390,      /* Fermi: GeForce 400/500 */
    GPU_FAMILY_NVIDIA_470,      /* Kepler: GeForce 600/700 */
    GPU_FAMILY_NVIDIA_580,      /* Maxwell, Pascal y Volta: GTX 750/900/1000 */
    GPU_FAMILY_NVIDIA_OPEN      /* Turing y posteriores: GTX 1600, RTX */
} GpuFamily;

#define PCI_VENDOR_NVIDIA 0x10de
#define PCI_VENDOR_AMD    0x1002
#define PCI_VENDOR_INTEL  0x8086

static gboolean hardware_has_prefix_any(const gchar *text, const gchar * const *prefixes)
{
    for (; *prefixes; prefixes++)
        if (g_str_has_prefix(text, *prefixes))
            return TRUE;
    return FALSE;
}

/* Generación de una NVIDIA por el nombre en clave del chip, que es la
 * primera palabra del modelo en lspci: "GB203 [GeForce RTX 5070 Ti]". */
static GpuFamily hardware_nvidia_family(const gchar *device)
{
    static const gchar * const maxwell_pascal[] = { "GM", "GP", "GV", NULL };
    static const gchar * const tesla[] = { "GT2", "G8", "G9", "MCP", "C7", "C8", NULL };
    static const gchar * const ancient[] = { "NV", "G7", NULL };

    if (strstr(device, "RTX"))                        return GPU_FAMILY_NVIDIA_OPEN;
    if (hardware_has_prefix_any(device, maxwell_pascal)) return GPU_FAMILY_NVIDIA_580;
    if (g_str_has_prefix(device, "GK"))               return GPU_FAMILY_NVIDIA_470;
    if (g_str_has_prefix(device, "GF"))               return GPU_FAMILY_NVIDIA_390;
    if (hardware_has_prefix_any(device, tesla))       return GPU_FAMILY_NVIDIA_340;
    if (hardware_has_prefix_any(device, ancient))     return GPU_FAMILY_NVIDIA_NOUVEAU;

    // Turing (TU), Ampere (GA), Ada (AD), Blackwell (GB) y lo que venga
    // después: una NVIDIA que lspci aún no conoce es casi siempre nueva.
    return GPU_FAMILY_NVIDIA_OPEN;
}

/* Intel integradas de 2ª y 3ª generación (i8xx, i915, i945, G33, Atom
 * Pineview), que el Mesa actual ya no cubre bien. */
static gboolean hardware_intel_is_old(const gchar *device)
{
    static const gchar * const old_chips[] = {
        "82810", "82815", "82830", "82845", "82852", "82855", "82865",
        "82915", "915G", "82945", "945G", "82G33", "82Q33", "82Q35",
        "D4xx/D5xx/N4xx/N5xx", NULL
    };
    for (const gchar * const *chip = old_chips; *chip; chip++)
        if (strstr(device, *chip))
            return TRUE;
    return FALSE;
}

static gboolean hardware_vendor_is_virtual(guint vendor_id)
{
    switch (vendor_id) {
        case 0x15ad:  /* VMware */
        case 0x80ee:  /* VirtualBox */
        case 0x1af4:  /* virtio */
        case 0x1b36:  /* QXL (QEMU/SPICE) */
        case 0x1234:  /* QEMU estándar (bochs) */
        case 0x1414:  /* Hyper-V */
        case 0x1013:  /* Cirrus emulada */
            return TRUE;
        default:
            return FALSE;
    }
}

static GpuFamily hardware_gpu_family(const HardwarePciDevice *gpu)
{
    if (gpu->vendor_id == PCI_VENDOR_NVIDIA) return hardware_nvidia_family(gpu->device);
    if (gpu->vendor_id == PCI_VENDOR_AMD)    return GPU_FAMILY_AMD;
    if (gpu->vendor_id == PCI_VENDOR_INTEL)
        return hardware_intel_is_old(gpu->device) ? GPU_FAMILY_INTEL_OLD : GPU_FAMILY_INTEL;
    if (hardware_vendor_is_virtual(gpu->vendor_id)) return GPU_FAMILY_VIRTUAL;
    return GPU_FAMILY_NONE;
}

/* Driver recomendado para un conjunto de gráficas y un kernel. */
static VideoDriverType hardware_recommend_video_driver(GPtrArray *gpus, const gchar *kernel)
{
    // El enum va de menos a más potente: gana la familia más alta
    GpuFamily best = GPU_FAMILY_NONE;
    for (guint i = 0; i < gpus->len; i++) {
        GpuFamily family = hardware_gpu_family(g_ptr_array_index(gpus, i));
        if (family > best) best = family;
    }

    switch (best) {
        case GPU_FAMILY_NVIDIA_OPEN:
            // El paquete precompilado solo existe para linux y linux-lts;
            // con cualquier otro kernel (zen, hardened...) hace falta dkms.
            if (g_strcmp0(kernel, "linux") == 0)     return VIDEO_DRIVER_NVIDIA_OPEN;
            if (g_strcmp0(kernel, "linux-lts") == 0) return VIDEO_DRIVER_NVIDIA_OPEN_LTS;
            return VIDEO_DRIVER_NVIDIA_OPEN_DKMS;
        case GPU_FAMILY_NVIDIA_580:  return VIDEO_DRIVER_NVIDIA_580XX;
        case GPU_FAMILY_NVIDIA_470:  return VIDEO_DRIVER_NVIDIA_470XX;
        case GPU_FAMILY_NVIDIA_390:  return VIDEO_DRIVER_NVIDIA_390XX;
        case GPU_FAMILY_NVIDIA_340:  return VIDEO_DRIVER_NVIDIA_340XX;
        case GPU_FAMILY_INTEL_OLD:   return VIDEO_DRIVER_MESA_AMBER;
        case GPU_FAMILY_VIRTUAL:     return VIDEO_DRIVER_VIRTUAL_MACHINE;
        default:                     return VIDEO_DRIVER_OPEN_SOURCE;
    }
}

static void apply_auto_video_driver(GString *content, gpointer user_data)
{
    vars_upsert_after_with_comment(content, "DRIVER_VIDEO", user_data,
                                   "SELECTED_KERNEL", "Driver de Video");
}

void window_hardware_auto_select_video_driver(void)
{
    // Lo que el usuario eligió a mano en esta sesión no se toca
    if (g_video_driver_user_chosen)
        return;

    static const gchar * const classes[] = { "0x03", NULL };
    GPtrArray *gpus = hardware_find_pci(classes);
    g_autofree gchar *kernel = vars_get("SELECTED_KERNEL");
    VideoDriverType driver = hardware_recommend_video_driver(gpus, kernel ? kernel : "linux");
    g_ptr_array_unref(gpus);

    const char *name = window_hardware_get_video_driver_name(driver);
    vars_update(apply_auto_video_driver, (gpointer)name);
    LOG_INFO("Driver de video elegido automáticamente: %s (kernel %s)",
             name, kernel ? kernel : "linux");

    // Si la ventana ya existe, que muestre la nueva elección
    if (g_hardware_instance) {
        g_hardware_instance->current_video_driver = driver;
        if (g_hardware_instance->driver_video_combo) {
            g_hardware_suppress_changes = TRUE;
            adw_combo_row_set_selected(g_hardware_instance->driver_video_combo, driver);
            g_hardware_suppress_changes = FALSE;
        }
    }
}

char* window_hardware_get_graphics_card_info(void)
{
    static const gchar * const classes[] = { "0x03", NULL };
    GPtrArray *cards = hardware_find_pci(classes);
    GString *gpu_list = g_string_new("");

    for (guint i = 0; i < cards->len; i++) {
        HardwarePciDevice *dev = g_ptr_array_index(cards, i);

        // "GB203 [GeForce RTX 5070 Ti]" -> "GeForce RTX 5070 Ti"
        g_autofree gchar *name = NULL;
        const gchar *open = strrchr(dev->device, '[');
        const gchar *close = open ? strchr(open, ']') : NULL;
        if (open && close && close > open + 1)
            name = g_strndup(open + 1, close - open - 1);
        else
            name = g_strdup(dev->device);

        if (gpu_list->len > 0)
            g_string_append(gpu_list, "\n");  // Separador entre GPUs
        g_string_append(gpu_list, name);
    }
    g_ptr_array_unref(cards);

    char *result;
    if (gpu_list->len > 0) {
        result = g_string_free(gpu_list, FALSE);
    } else {
        g_string_free(gpu_list, TRUE);
        result = g_strdup("Tarjeta gráfica genérica detectada");
    }

    LOG_INFO("Tarjeta gráfica detectada: %s", result);
    return result;
}

char* window_hardware_get_audio_card_info(void)
{
    static const gchar * const classes[] = { "0x0401", "0x0403", NULL };
    GPtrArray *cards = hardware_find_pci(classes);
    char *result = NULL;

    if (cards->len > 0) {
        HardwarePciDevice *dev = g_ptr_array_index(cards, 0);
        result = g_strstrip(g_strdup_printf("%s %s", dev->vendor, dev->device));
        if (g_str_has_suffix(result, " Audio Controller"))
            result[strlen(result) - strlen(" Audio Controller")] = '\0';
    }
    g_ptr_array_unref(cards);

    if (!result || !*result) {
        g_free(result);
        result = g_strdup("Tarjeta de audio genérica detectada");
    }

    LOG_INFO("Tarjeta de audio detectada: %s", result);
    return result;
}

char* window_hardware_get_wifi_card_info(void)
{
    // 0x0280: "Network controller", la clase de las tarjetas inalámbricas
    static const gchar * const classes[] = { "0x0280", NULL };
    GPtrArray *cards = hardware_find_pci(classes);
    char *result = NULL;

    if (cards->len > 0) {
        HardwarePciDevice *dev = g_ptr_array_index(cards, 0);
        result = hardware_first_words(dev->device, 4);
        if (!*result) {
            g_free(result);
            result = g_strdup("WiFi");
        }
    }
    g_ptr_array_unref(cards);

    // Adaptadores que no son PCI (USB): basta con que haya una interfaz
    if (!result) {
        g_autofree gchar *iface = hardware_wireless_interface();
        if (iface)
            result = g_strdup_printf("WiFi (%s)", iface);
    }

    if (result)
        LOG_INFO("WiFi detectado: %s", result);
    return result;
}

/* Nombre de un dispositivo USB según la base de datos de lsusb
 * ("Intel Corp. AX201 Bluetooth"). NULL si lsusb no está o no lo conoce. */
static gchar *hardware_usb_name(const gchar *vendor, const gchar *product)
{
    g_autofree gchar *id = g_strdup_printf("%s:%s", vendor, product);
    const gchar *argv[] = { "lsusb", "-d", id, NULL };
    g_autofree gchar *out = NULL;

    if (!g_spawn_sync(NULL, (gchar **)argv, NULL,
                      G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                      NULL, NULL, &out, NULL, NULL, NULL) || !out)
        return NULL;

    gchar *newline = strchr(out, '\n');
    if (newline) *newline = '\0';

    const gchar *name = strstr(out, id);
    if (!name) return NULL;
    name += strlen(id);
    while (*name == ' ') name++;
    if (!*name) return NULL;

    // "Intel Corp. AX201 Bluetooth" -> "AX201 Bluetooth": lsusb antepone el
    // fabricante, que suele ocupar dos palabras; se muestran tres como mucho.
    g_auto(GStrv) words = g_strsplit(name, " ", 3);
    if (g_strv_length(words) == 3 && *g_strstrip(words[2]))
        return hardware_first_words(words[2], 3);
    return g_strdup(name);
}

/* Busca un adaptador Bluetooth USB por su clase de interfaz (e0/01/01), que
 * no depende del nombre que le dé lsusb ni de que el driver esté cargado. */
static gchar *hardware_find_usb_bluetooth(void)
{
    const gchar *base = "/sys/bus/usb/devices";
    GDir *dir = g_dir_open(base, 0, NULL);
    if (!dir) return NULL;

    gchar *result = NULL;
    const gchar *entry;
    while (!result && (entry = g_dir_read_name(dir))) {
        // Las interfaces se llaman "1-14:1.0"; los dispositivos, "1-14"
        const gchar *colon = strchr(entry, ':');
        if (!colon) continue;

        g_autofree gchar *iface_dir = g_build_filename(base, entry, NULL);
        g_autofree gchar *cls   = hardware_read_sysfs(iface_dir, "bInterfaceClass");
        g_autofree gchar *sub   = hardware_read_sysfs(iface_dir, "bInterfaceSubClass");
        g_autofree gchar *proto = hardware_read_sysfs(iface_dir, "bInterfaceProtocol");
        if (g_strcmp0(cls, "e0") != 0 || g_strcmp0(sub, "01") != 0 || g_strcmp0(proto, "01") != 0)
            continue;

        g_autofree gchar *dev_name = g_strndup(entry, colon - entry);
        g_autofree gchar *dev_dir = g_build_filename(base, dev_name, NULL);
        g_autofree gchar *vendor  = hardware_read_sysfs(dev_dir, "idVendor");
        g_autofree gchar *product = hardware_read_sysfs(dev_dir, "idProduct");

        if (vendor && product)
            result = hardware_usb_name(vendor, product);
        if (!result) {
            g_autofree gchar *usb_product = hardware_read_sysfs(dev_dir, "product");
            if (usb_product && *usb_product)
                result = g_strdup(usb_product);
            else if (vendor && product)
                result = g_strdup_printf("Bluetooth USB (%s:%s)", vendor, product);
            else
                result = g_strdup("Bluetooth USB");
        }
    }
    g_dir_close(dir);
    return result;
}

char* window_hardware_get_bluetooth_card_info(void)
{
    // 1. Adaptadores USB (la gran mayoría, también los integrados en la WiFi)
    char *result = hardware_find_usb_bluetooth();

    // 2. Cualquier otro (UART, SDIO, PCI) que el kernel ya haya registrado
    if (!result) {
        GDir *dir = g_dir_open("/sys/class/bluetooth", 0, NULL);
        if (dir) {
            const gchar *entry;
            while ((entry = g_dir_read_name(dir))) {
                if (g_str_has_prefix(entry, "hci") && !strchr(entry, ':')) {
                    result = g_strdup_printf("Bluetooth (%s)", entry);
                    break;
                }
            }
            g_dir_close(dir);
        }
    }

    if (result)
        LOG_INFO("Bluetooth detectado: %s", result);
    else
        LOG_INFO("No se detectó ningún adaptador Bluetooth");
    return result;
}

void window_hardware_update_hardware_descriptions(WindowHardwareData *data)
{
    if (!data || !data->hardware_info) return;

    // Actualizar descripción de video
    if (data->hardware_info->graphics_card_name) {
        window_hardware_update_video_description(data, data->hardware_info->graphics_card_name);
    }

    // Actualizar descripción de audio
    if (data->hardware_info->audio_card_name) {
        window_hardware_update_audio_description(data, data->hardware_info->audio_card_name);
    }

    // Actualizar subtítulo de WiFi
    if (data->driver_wifi_combo) {
        if (data->hardware_info->wifi_detected && data->hardware_info->wifi_card_name) {
            g_object_set(data->driver_wifi_combo, "subtitle", data->hardware_info->wifi_card_name, NULL);
            gtk_widget_set_sensitive(GTK_WIDGET(data->driver_wifi_combo), TRUE);
        } else {
            g_object_set(data->driver_wifi_combo, "subtitle",
                i18n_t("No se detectó tarjeta WiFi"), NULL);
            gtk_widget_set_sensitive(GTK_WIDGET(data->driver_wifi_combo), FALSE);
        }
    }

    // Actualizar subtítulo de Bluetooth
    if (data->driver_bluetooth_combo) {
        if (data->hardware_info->bluetooth_detected && data->hardware_info->bluetooth_card_name) {
            g_object_set(data->driver_bluetooth_combo, "subtitle", data->hardware_info->bluetooth_card_name, NULL);
            gtk_widget_set_sensitive(GTK_WIDGET(data->driver_bluetooth_combo), TRUE);
        } else {
            g_object_set(data->driver_bluetooth_combo, "subtitle",
                i18n_t("No se detectó dispositivo Bluetooth"), NULL);
            gtk_widget_set_sensitive(GTK_WIDGET(data->driver_bluetooth_combo), FALSE);
        }
    }

    LOG_INFO("Descripciones de hardware actualizadas");
}

void window_hardware_update_video_description(WindowHardwareData *data, const char *graphics_card)
{
    if (!data || !graphics_card) return;

    // Buscar el grupo de video en el builder
    GObject *video_group = gtk_builder_get_object(data->builder, "video_group");
    if (!video_group) {
        LOG_WARNING("No se pudo encontrar el grupo de video");
        return;
    }

    // Crear el texto con formato y color azul negrita con salto de línea
    // Escapar: el nombre viene de lspci y puede contener '&' o '<', que
    // rompen el marcado Pango.
    char *description_markup = g_markup_printf_escaped(
        "%s\n<span color='#5fa3f5' weight='bold'>%s</span>",
        i18n_t("Tu tarjeta Gráfica es:"),
        graphics_card
    );

    // Actualizar la descripción del grupo
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(video_group), description_markup);

    g_free(description_markup);
    LOG_INFO("Descripción de video actualizada con: %s", graphics_card);
}

void window_hardware_update_audio_description(WindowHardwareData *data, const char *audio_card)
{
    if (!data || !audio_card) return;

    // Buscar el grupo de audio en el builder
    GObject *audio_group = gtk_builder_get_object(data->builder, "audio_group");
    if (!audio_group) {
        LOG_WARNING("No se pudo encontrar el grupo de audio");
        return;
    }

    // Crear el texto con formato con salto de línea
    // Escapar: el nombre viene de lspci y puede contener '&' o '<', que
    // rompen el marcado Pango.
    char *description_markup = g_markup_printf_escaped(
        "%s\n<span color='#5fa3f5' weight='bold'>%s</span>",
        i18n_t("Tu tarjeta Audio es:"),
        audio_card
    );

    // Actualizar la descripción del grupo
    adw_preferences_group_set_description(ADW_PREFERENCES_GROUP(audio_group), description_markup);

    g_free(description_markup);
    LOG_INFO("Descripción de audio actualizada con: %s", audio_card);
}

// Callbacks de botones
void on_hardware_close_button_clicked(GtkButton *button, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData *)user_data;
    if (!data) return;

    // «Cerrar» guarda igual que «Guardar». Antes descartaba lo elegido sin
    // avisar, y lo que se había marcado no llegaba a instalarse.
    on_hardware_save_button_clicked(button, user_data);

    // Si no se pudo guardar, «Guardar» deja la ventana abierta; «Cerrar» cierra siempre
    if (data->window && gtk_widget_get_visible(GTK_WIDGET(data->window)))
        window_hardware_hide(data);
}

// Cierre de la ventana desde fuera (Alt+F4, gestor de ventanas): también guarda
static gboolean on_hardware_close_request(GtkWindow *window, gpointer user_data)
{
    on_hardware_close_button_clicked(NULL, user_data);
    return TRUE;    // la ventana ya está oculta: que GTK no haga nada más
}

void on_hardware_save_button_clicked(GtkButton *button, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData*)user_data;
    if (!data) return;

    // Guardar configuración
    if (window_hardware_save_to_variables(data)) {
        LOG_INFO("Configuración de hardware guardada correctamente");
    } else {
        LOG_ERROR("Error al guardar configuración de hardware");
    }

    // Cerrar ventana
    window_hardware_hide(data);
}

// Callbacks de combo boxes
void on_video_driver_combo_changed(AdwComboRow *combo, GParamSpec *pspec, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData*)user_data;
    if (!data) return;

    // Cambios provocados por la propia aplicación (carga, traducción)
    if (g_hardware_suppress_changes) return;

    guint selected = adw_combo_row_get_selected(combo);
    if (selected == GTK_INVALID_LIST_POSITION) return;
    VideoDriverType old_driver = data->current_video_driver;
    data->current_video_driver = (VideoDriverType)selected;
    g_video_driver_user_chosen = TRUE;

    const char *old_name = window_hardware_get_video_driver_name(old_driver);
    const char *new_name = window_hardware_get_video_driver_name(data->current_video_driver);

    window_hardware_log_driver_change("Video", old_name, new_name);

    // Guardar automáticamente en variables.sh
    window_hardware_save_driver_variables(data);
}

void on_audio_driver_combo_changed(AdwComboRow *combo, GParamSpec *pspec, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData*)user_data;
    if (!data) return;

    // Cambios provocados por la propia aplicación (carga, traducción)
    if (g_hardware_suppress_changes) return;

    guint selected = adw_combo_row_get_selected(combo);
    if (selected == GTK_INVALID_LIST_POSITION) return;
    AudioDriverType old_driver = data->current_audio_driver;
    data->current_audio_driver = (AudioDriverType)selected;

    const char *old_name = window_hardware_get_audio_driver_name(old_driver);
    const char *new_name = window_hardware_get_audio_driver_name(data->current_audio_driver);

    window_hardware_log_driver_change("Audio", old_name, new_name);

    // Guardar automáticamente en variables.sh
    window_hardware_save_driver_variables(data);
}

void on_wifi_driver_combo_changed(AdwComboRow *combo, GParamSpec *pspec, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData*)user_data;
    if (!data) return;

    // Cambios provocados por la propia aplicación (carga, traducción)
    if (g_hardware_suppress_changes) return;

    guint selected = adw_combo_row_get_selected(combo);
    if (selected == GTK_INVALID_LIST_POSITION) return;
    WifiDriverType old_driver = data->current_wifi_driver;
    data->current_wifi_driver = (WifiDriverType)selected;
    g_wifi_driver_user_chosen = TRUE;

    const char *old_name = window_hardware_get_wifi_driver_name(old_driver);
    const char *new_name = window_hardware_get_wifi_driver_name(data->current_wifi_driver);

    window_hardware_log_driver_change("WiFi", old_name, new_name);

    // Guardar automáticamente en variables.sh
    window_hardware_save_driver_variables(data);
}

void on_bluetooth_driver_combo_changed(AdwComboRow *combo, GParamSpec *pspec, gpointer user_data)
{
    WindowHardwareData *data = (WindowHardwareData*)user_data;
    if (!data) return;

    // Cambios provocados por la propia aplicación (carga, traducción)
    if (g_hardware_suppress_changes) return;

    guint selected = adw_combo_row_get_selected(combo);
    if (selected == GTK_INVALID_LIST_POSITION) return;
    BluetoothDriverType old_driver = data->current_bluetooth_driver;
    data->current_bluetooth_driver = (BluetoothDriverType)selected;
    g_bluetooth_driver_user_chosen = TRUE;

    const char *old_name = window_hardware_get_bluetooth_driver_name(old_driver);
    const char *new_name = window_hardware_get_bluetooth_driver_name(data->current_bluetooth_driver);

    window_hardware_log_driver_change("Bluetooth", old_name, new_name);

    // Guardar automáticamente en variables.sh
    window_hardware_save_driver_variables(data);
}

// Funciones de nombres de drivers
const char* window_hardware_get_video_driver_name(VideoDriverType driver)
{
    switch (driver) {
        case VIDEO_DRIVER_OPEN_SOURCE:      return "Open Source";
        case VIDEO_DRIVER_NVIDIA_OPEN:      return "nvidia-open";
        case VIDEO_DRIVER_NVIDIA_OPEN_LTS:  return "nvidia-open-lts";
        case VIDEO_DRIVER_NVIDIA_OPEN_DKMS: return "nvidia-open-dkms";
        case VIDEO_DRIVER_NVIDIA_580XX:     return "nvidia-580xx-dkms";
        case VIDEO_DRIVER_NVIDIA_470XX:     return "nvidia-470xx-dkms";
        case VIDEO_DRIVER_NVIDIA_390XX:     return "nvidia-390xx-dkms";
        case VIDEO_DRIVER_NVIDIA_340XX:     return "nvidia-340xx-dkms";
        case VIDEO_DRIVER_MESA_AMBER:       return "mesa-amber";
        case VIDEO_DRIVER_VIRTUAL_MACHINE:  return "Máquina Virtual";
        default: return "Desconocido";
    }
}

const char* window_hardware_get_audio_driver_name(AudioDriverType driver)
{
    switch (driver) {
        case AUDIO_DRIVER_ALSA: return "Alsa Audio";
        case AUDIO_DRIVER_PIPEWIRE: return "pipewire";
        case AUDIO_DRIVER_PULSEAUDIO: return "pulseaudio";
        case AUDIO_DRIVER_JACK2: return "Jack2";
        default: return "Desconocido";
    }
}

const char* window_hardware_get_wifi_driver_name(WifiDriverType driver)
{
    switch (driver) {
        case WIFI_DRIVER_NONE: return "Ninguno";
        case WIFI_DRIVER_OPEN_SOURCE: return "Open Source";
        case WIFI_DRIVER_BROADCOM_WL: return "broadcom-wl";
        case WIFI_DRIVER_REALTEK: return "Realtek";
        default: return "Desconocido";
    }
}

const char* window_hardware_get_bluetooth_driver_name(BluetoothDriverType driver)
{
    switch (driver) {
        case BLUETOOTH_DRIVER_NONE: return "Ninguno";
        case BLUETOOTH_DRIVER_BLUETOOTHCTL: return "bluetoothctl (terminal)";
        case BLUETOOTH_DRIVER_BLUEMAN: return "blueman (Graphical)";
        default: return "Desconocido";
    }
}

// Funciones de persistencia

// Busca `value` entre los nombres que devuelve `name_of` (la misma función que
// se usa al guardar, así ambas direcciones no pueden desincronizarse).
// Devuelve el índice del enum o -1 si no coincide con ninguno.
static int hardware_lookup_driver(const char *value, const char *(*name_of)(int))
{
    if (!value) return -1;

    for (int i = 0; ; i++) {
        const char *name = name_of(i);
        if (g_strcmp0(name, "Desconocido") == 0)
            return -1;
        if (g_ascii_strcasecmp(value, name) == 0)
            return i;
    }
}

static const char *video_name_of(int i)     { return window_hardware_get_video_driver_name((VideoDriverType)i); }
static const char *audio_name_of(int i)     { return window_hardware_get_audio_driver_name((AudioDriverType)i); }
static const char *wifi_name_of(int i)      { return window_hardware_get_wifi_driver_name((WifiDriverType)i); }
static const char *bluetooth_name_of(int i) { return window_hardware_get_bluetooth_driver_name((BluetoothDriverType)i); }

// Refleja en los combos los drivers actuales sin disparar guardados
static void hardware_apply_drivers_to_ui(WindowHardwareData *data)
{
    g_hardware_suppress_changes = TRUE;

    if (data->driver_video_combo)
        adw_combo_row_set_selected(data->driver_video_combo, data->current_video_driver);
    if (data->driver_sonido_combo)
        adw_combo_row_set_selected(data->driver_sonido_combo, data->current_audio_driver);
    if (data->driver_wifi_combo)
        adw_combo_row_set_selected(data->driver_wifi_combo, data->current_wifi_driver);
    if (data->driver_bluetooth_combo)
        adw_combo_row_set_selected(data->driver_bluetooth_combo, data->current_bluetooth_driver);

    g_hardware_suppress_changes = FALSE;
}

gboolean window_hardware_load_from_variables(WindowHardwareData *data)
{
    if (!data) return FALSE;

    GHashTable *vars = vars_load_all();
    if (!vars) {
        LOG_WARNING("No se pudo cargar variables.sh");
        hardware_apply_drivers_to_ui(data);
        return FALSE;
    }

    int idx;

    idx = hardware_lookup_driver(g_hash_table_lookup(vars, "DRIVER_VIDEO"), video_name_of);
    if (idx >= 0) data->current_video_driver = (VideoDriverType)idx;

    idx = hardware_lookup_driver(g_hash_table_lookup(vars, "DRIVER_AUDIO"), audio_name_of);
    if (idx >= 0) data->current_audio_driver = (AudioDriverType)idx;

    idx = hardware_lookup_driver(g_hash_table_lookup(vars, "DRIVER_WIFI"), wifi_name_of);
    if (idx >= 0) data->current_wifi_driver = (WifiDriverType)idx;

    idx = hardware_lookup_driver(g_hash_table_lookup(vars, "DRIVER_BLUETOOTH"), bluetooth_name_of);
    if (idx >= 0) data->current_bluetooth_driver = (BluetoothDriverType)idx;

    g_hash_table_unref(vars);

    // Actualizar la UI con los valores cargados
    hardware_apply_drivers_to_ui(data);

    LOG_INFO("Configuración de drivers cargada desde variables.sh");
    return TRUE;
}



// Función para auto-seleccionar índice 0 en driver_video_combo


gboolean window_hardware_save_to_variables(WindowHardwareData *data)
{
    if (!data) return FALSE;

    return window_hardware_save_driver_variables(data);
}

static void apply_hardware_drivers(GString *content, gpointer user_data)
{
    WindowHardwareData *data = user_data;

    vars_upsert_after_with_comment(content, "DRIVER_VIDEO",     window_hardware_get_video_driver_name(data->current_video_driver),         "SELECTED_KERNEL", "Driver de Video");
    vars_upsert_after_with_comment(content, "DRIVER_AUDIO",     window_hardware_get_audio_driver_name(data->current_audio_driver),         "DRIVER_VIDEO",    "Driver de Audio");
    vars_upsert_after_with_comment(content, "DRIVER_WIFI",      window_hardware_get_wifi_driver_name(data->current_wifi_driver),           "DRIVER_AUDIO",    "Driver de WiFi");
    vars_upsert_after_with_comment(content, "DRIVER_BLUETOOTH", window_hardware_get_bluetooth_driver_name(data->current_bluetooth_driver), "DRIVER_WIFI",     "Driver de Bluetooth");
}

gboolean window_hardware_save_driver_variables(WindowHardwareData *data)
{
    if (!data) return FALSE;

    if (!vars_update(apply_hardware_drivers, data))
        return FALSE;

    LOG_INFO("Drivers guardados en variables.sh:");
    LOG_INFO("  Video: %s", window_hardware_get_video_driver_name(data->current_video_driver));
    LOG_INFO("  Audio: %s", window_hardware_get_audio_driver_name(data->current_audio_driver));
    LOG_INFO("  WiFi: %s", window_hardware_get_wifi_driver_name(data->current_wifi_driver));
    LOG_INFO("  Bluetooth: %s", window_hardware_get_bluetooth_driver_name(data->current_bluetooth_driver));

    return TRUE;
}

// Funciones de utilidad
void window_hardware_log_driver_change(const char *component, const char *old_driver, const char *new_driver)
{
    if (!component || !old_driver || !new_driver) return;

    LOG_INFO("Driver de %s cambiado: %s -> %s", component, old_driver, new_driver);
}

void window_hardware_free_hardware_info(HardwareInfo *info)
{
    if (!info) return;

    g_free(info->graphics_card_name);
    g_free(info->audio_card_name);
    g_free(info->wifi_card_name);
    g_free(info->bluetooth_card_name);
    g_free(info);
}

void window_hardware_cleanup(WindowHardwareData *data)
{
    if (!data) return;

    if (data->hardware_info) {
        window_hardware_free_hardware_info(data->hardware_info);
        data->hardware_info = NULL;
    }

    if (data->builder) {
        g_object_unref(data->builder);
        data->builder = NULL;
    }

    g_free(data);
    LOG_INFO("WindowHardwareData limpiada");
}

/* ---- Selección automática de WiFi y Bluetooth --------------------------- */

#define PCI_VENDOR_BROADCOM 0x14e4
#define PCI_VENDOR_REALTEK  0x10ec

/* Nombre de la primera interfaz inalámbrica que ya tiene driver cargado
 * ("wlan0"), sea PCI o USB. NULL si no hay ninguna. */
static gchar *hardware_wireless_interface(void)
{
    const gchar *base = "/sys/class/net";
    GDir *dir = g_dir_open(base, 0, NULL);
    if (!dir) return NULL;

    gchar *result = NULL;
    const gchar *entry;
    while (!result && (entry = g_dir_read_name(dir))) {
        g_autofree gchar *wireless = g_build_filename(base, entry, "wireless", NULL);
        if (g_file_test(wireless, G_FILE_TEST_IS_DIR))
            result = g_strdup(entry);
    }
    g_dir_close(dir);
    return result;
}

/* Chips Realtek para los que existen los drivers externos que instala la
 * opción "Realtek" (rtl8821ce y rtw88): 8821CE, 8822BE, 8822CE y 8723DE.
 * El resto de Realtek funciona con el driver del kernel. */
static gboolean hardware_realtek_needs_external_driver(guint device_id)
{
    switch (device_id) {
        case 0xb821: case 0xc821:   /* RTL8821CE */
        case 0xb822:                /* RTL8822BE */
        case 0xc822: case 0xc82f:   /* RTL8822CE */
        case 0xd723:                /* RTL8723DE */
            return TRUE;
        default:
            return FALSE;
    }
}

/* Driver WiFi recomendado: `cards` son las tarjetas PCI inalámbricas y
 * `has_interface` indica si hay alguna interfaz inalámbrica activa (cubre
 * los adaptadores USB, que no aparecen como PCI). */
static WifiDriverType hardware_recommend_wifi_driver(GPtrArray *cards, gboolean has_interface)
{
    if (cards->len == 0)
        return has_interface ? WIFI_DRIVER_OPEN_SOURCE : WIFI_DRIVER_NONE;

    for (guint i = 0; i < cards->len; i++) {
        const HardwarePciDevice *card = g_ptr_array_index(cards, i);
        if (card->vendor_id == PCI_VENDOR_BROADCOM)
            return WIFI_DRIVER_BROADCOM_WL;
        if (card->vendor_id == PCI_VENDOR_REALTEK &&
            hardware_realtek_needs_external_driver(card->device_id))
            return WIFI_DRIVER_REALTEK;
    }
    return WIFI_DRIVER_OPEN_SOURCE;
}

typedef struct {
    const char *wifi;       /* NULL = no cambiar */
    const char *bluetooth;  /* NULL = no cambiar */
} AutoNetworkDrivers;

static void apply_auto_network_drivers(GString *content, gpointer user_data)
{
    const AutoNetworkDrivers *drivers = user_data;
    if (drivers->wifi)
        vars_upsert_after_with_comment(content, "DRIVER_WIFI", drivers->wifi,
                                       "DRIVER_AUDIO", "Driver de WiFi");
    if (drivers->bluetooth)
        vars_upsert_after_with_comment(content, "DRIVER_BLUETOOTH", drivers->bluetooth,
                                       "DRIVER_WIFI", "Driver de Bluetooth");
}

/* Elige WiFi y Bluetooth según lo detectado, salvo lo que el usuario ya
 * haya elegido a mano en esta sesión. */
static void hardware_auto_select_network_drivers(void)
{
    AutoNetworkDrivers drivers = { NULL, NULL };
    WifiDriverType wifi = WIFI_DRIVER_NONE;
    BluetoothDriverType bluetooth = BLUETOOTH_DRIVER_NONE;

    if (!g_wifi_driver_user_chosen) {
        static const gchar * const classes[] = { "0x0280", NULL };
        GPtrArray *cards = hardware_find_pci(classes);
        g_autofree gchar *iface = hardware_wireless_interface();
        wifi = hardware_recommend_wifi_driver(cards, iface != NULL);
        g_ptr_array_unref(cards);
        drivers.wifi = window_hardware_get_wifi_driver_name(wifi);
    }

    if (!g_bluetooth_driver_user_chosen) {
        g_autofree gchar *adapter = window_hardware_get_bluetooth_card_info();
        bluetooth = adapter ? BLUETOOTH_DRIVER_BLUETOOTHCTL : BLUETOOTH_DRIVER_NONE;
        drivers.bluetooth = window_hardware_get_bluetooth_driver_name(bluetooth);
    }

    if (!drivers.wifi && !drivers.bluetooth)
        return;

    vars_update(apply_auto_network_drivers, &drivers);
    LOG_INFO("Drivers de red elegidos automáticamente: WiFi=%s Bluetooth=%s",
             drivers.wifi ? drivers.wifi : "(sin cambios)",
             drivers.bluetooth ? drivers.bluetooth : "(sin cambios)");

    // Si la ventana ya existe, que muestre la nueva elección
    if (g_hardware_instance) {
        if (drivers.wifi)      g_hardware_instance->current_wifi_driver = wifi;
        if (drivers.bluetooth) g_hardware_instance->current_bluetooth_driver = bluetooth;
        hardware_apply_drivers_to_ui(g_hardware_instance);
    }
}

// Devuelve la instancia solo si ya existe (no la crea ni lanza la detección)
WindowHardwareData* window_hardware_peek_instance(void)
{
    return g_hardware_instance;
}

WindowHardwareData* window_hardware_get_instance(void)
{
    if (!g_hardware_instance) {
        g_hardware_instance = window_hardware_new();
        if (g_hardware_instance) {
            window_hardware_init(g_hardware_instance);
        }
    }
    return g_hardware_instance;
}

// Función para inicializar las variables de drivers por defecto al inicio de la aplicación
gboolean window_hardware_init_default_variables(void)
{
    gchar *config_content = NULL;
    GError *error = NULL;

    // Leer el archivo actual
    if (!vars_read_text(&config_content)) {
        if (error) {
            LOG_ERROR("No se pudo leer variables.sh: %s", error->message);
            g_error_free(error);
        }
        return FALSE;
    }

    GString *content = g_string_new(config_content);
    g_free(config_content);

    gboolean video_found     = strstr(content->str, "DRIVER_VIDEO=")     != NULL;
    gboolean audio_found     = strstr(content->str, "DRIVER_AUDIO=")     != NULL;
    gboolean wifi_found      = strstr(content->str, "DRIVER_WIFI=")      != NULL;
    gboolean bluetooth_found = strstr(content->str, "DRIVER_BLUETOOTH=") != NULL;

    if (!video_found)     vars_upsert_after_with_comment(content, "DRIVER_VIDEO",     "Open Source", "SELECTED_KERNEL", "Driver de Video");
    if (!audio_found)     vars_upsert_after_with_comment(content, "DRIVER_AUDIO",     "Alsa Audio",  "DRIVER_VIDEO",    "Driver de Audio");
    if (!wifi_found)      vars_upsert_after_with_comment(content, "DRIVER_WIFI",      "Ninguno",     "DRIVER_AUDIO",    "Driver de WiFi");
    if (!bluetooth_found) vars_upsert_after_with_comment(content, "DRIVER_BLUETOOTH", "Ninguno",     "DRIVER_WIFI",     "Driver de Bluetooth");

    if (!video_found || !audio_found || !wifi_found || !bluetooth_found) {
        vars_trim_trailing_newlines(content);
        if (!vars_write_file(content->str, &error)) {
            if (error) {
                LOG_ERROR("No se pudo escribir variables.sh: %s", error->message);
                g_error_free(error);
            }
            g_string_free(content, TRUE);
            return FALSE;
        }
        LOG_INFO("Variables de drivers de hardware inicializadas en variables.sh");
    } else {
        LOG_INFO("Variables de drivers ya existen en variables.sh");
    }

    g_string_free(content, TRUE);
    return TRUE;
}

// Función para inicialización automática al inicio de la aplicación
gboolean window_hardware_init_auto_variables(void)
{
    gboolean ok = window_hardware_init_default_variables();
    window_hardware_auto_select_video_driver();
    hardware_auto_select_network_drivers();
    return ok;
}

void window_hardware_update_language(WindowHardwareData *data)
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
            i18n_t("Hardware"));
    if (data->video_group)
        adw_preferences_group_set_title(data->video_group,
            i18n_t("Video"));
    if (data->audio_group)
        adw_preferences_group_set_title(data->audio_group,
            i18n_t("Audio"));
    if (data->network_group)
        adw_preferences_group_set_title(data->network_group,
            i18n_t("Red"));
    if (data->driver_video_combo) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->driver_video_combo),
            i18n_t("Driver de Video:"));
        GtkStringList *model = GTK_STRING_LIST(adw_combo_row_get_model(data->driver_video_combo));
        if (model) {
            guint sel = adw_combo_row_get_selected(data->driver_video_combo);
            const char *vm = i18n_t("Máquina Virtual");
            // Sustituir el ítem cambia la selección de forma transitoria:
            // que los handlers no lo tomen por una elección del usuario.
            g_hardware_suppress_changes = TRUE;
            gtk_string_list_splice(model, 9, 1, (const char * const[]){vm, NULL});
            adw_combo_row_set_selected(data->driver_video_combo, sel);
            g_hardware_suppress_changes = FALSE;
        }
    }
    if (data->driver_sonido_combo)
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->driver_sonido_combo),
            i18n_t("Driver de Audio:"));
    if (data->driver_wifi_combo) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->driver_wifi_combo),
            i18n_t("Wifi"));
        GtkStringList *model = GTK_STRING_LIST(adw_combo_row_get_model(data->driver_wifi_combo));
        if (model) {
            guint sel = adw_combo_row_get_selected(data->driver_wifi_combo);
            const char *none = i18n_t("Ninguno");
            // Sustituir el ítem cambia la selección de forma transitoria:
            // que los handlers no lo tomen por una elección del usuario.
            g_hardware_suppress_changes = TRUE;
            gtk_string_list_splice(model, 0, 1, (const char * const[]){none, NULL});
            adw_combo_row_set_selected(data->driver_wifi_combo, sel);
            g_hardware_suppress_changes = FALSE;
        }
    }
    if (data->driver_bluetooth_combo) {
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->driver_bluetooth_combo),
            i18n_t("Bluetooth:"));
        GtkStringList *model = GTK_STRING_LIST(adw_combo_row_get_model(data->driver_bluetooth_combo));
        if (model) {
            guint sel = adw_combo_row_get_selected(data->driver_bluetooth_combo);
            const char *none = i18n_t("Ninguno");
            // Sustituir el ítem cambia la selección de forma transitoria:
            // que los handlers no lo tomen por una elección del usuario.
            g_hardware_suppress_changes = TRUE;
            gtk_string_list_splice(model, 0, 1, (const char * const[]){none, NULL});
            adw_combo_row_set_selected(data->driver_bluetooth_combo, sel);
            g_hardware_suppress_changes = FALSE;
        }
    }

    // Re-aplicar descripciones de hardware con el idioma actual
    if (data->hardware_info)
        window_hardware_update_hardware_descriptions(data);
}
