#include "partition_manual.h"
#include "pe-window.h"
#include "variables_utils.h"
#include "config.h"
#include <string.h>
#include <stdlib.h>
#include <udisks/udisks.h>

#define BLOCK_BEGIN "# >>> PARTICIONADO MANUAL (generado por el editor; no editar) >>>"
#define BLOCK_END   "# <<< PARTICIONADO MANUAL <<<"

static PeWindow *g_editor = NULL;        /* editor actual (puntero débil) */
static gchar    *g_editor_disk = NULL;   /* disco para el que se creó */
static gboolean  g_stored = FALSE;       /* hay un bloque en variables.sh */

static PartitionManualFunc g_on_changed = NULL;
static PartitionManualFunc g_on_back = NULL;
static gpointer            g_callback_data = NULL;

/* Tamaño del disco en MiB leído de sysfs (sectores de 512 bytes). */
gint64 partition_manual_disk_size_mib(const gchar *disk_path)
{
    gchar *name = g_path_get_basename(disk_path);
    gchar *sys_path = g_strdup_printf("/sys/class/block/%s/size", name);
    gchar *contents = NULL;
    gint64 mib = 0;

    if (g_file_get_contents(sys_path, &contents, NULL, NULL))
        mib = (gint64)(g_ascii_strtoull(contents, NULL, 10) / 2048);  /* 512 B -> MiB */

    g_free(contents);
    g_free(sys_path);
    g_free(name);
    return mib;
}

void partition_manual_part_free(gpointer data)
{
    PartitionManualPart *part = data;
    if (!part) return;
    g_free(part->fs);
    g_free(part->label);
    g_free(part->mount);
    g_free(part);
}

static gint disk_part_compare(gconstpointer a, gconstpointer b)
{
    const PartitionManualPart *pa = *(PartitionManualPart * const *)a;
    const PartitionManualPart *pb = *(PartitionManualPart * const *)b;
    return (pa->start_mib > pb->start_mib) - (pa->start_mib < pb->start_mib);
}

/* Lee con UDisks2 la tabla de particiones real de `disk_path`, en el orden
 * en que ocupan el disco. Solo lee: no modifica nada en el disco. */
GPtrArray *partition_manual_read_disk(const gchar *disk_path, gboolean *is_gpt_out)
{
    GPtrArray *parts = g_ptr_array_new_with_free_func(partition_manual_part_free);
    gboolean is_gpt = TRUE;
    GError *error = NULL;

    if (is_gpt_out) *is_gpt_out = TRUE;
    if (!disk_path || !*disk_path) return parts;

    UDisksClient *client = udisks_client_new_sync(NULL, &error);
    if (!client) {
        LOG_WARNING("No se pudo consultar UDisks2 (%s)",
                    error ? error->message : "error desconocido");
        g_clear_error(&error);
        return parts;
    }

    GList *objects = g_dbus_object_manager_get_objects(udisks_client_get_object_manager(client));
    const gchar *disk_object_path = NULL;

    /* 1. El objeto del disco y su tipo de tabla */
    for (GList *l = objects; l != NULL; l = l->next) {
        UDisksObject *object = UDISKS_OBJECT(l->data);
        UDisksBlock *block = udisks_object_peek_block(object);
        UDisksPartitionTable *table = udisks_object_peek_partition_table(object);

        if (block && table && g_strcmp0(udisks_block_get_device(block), disk_path) == 0) {
            disk_object_path = g_dbus_object_get_object_path(G_DBUS_OBJECT(object));
            is_gpt = g_strcmp0(udisks_partition_table_get_type_(table), "gpt") == 0;
            break;
        }
    }

    /* 2. Sus particiones */
    for (GList *l = objects; disk_object_path != NULL && l != NULL; l = l->next) {
        UDisksObject *object = UDISKS_OBJECT(l->data);
        UDisksPartition *partition = udisks_object_peek_partition(object);
        UDisksBlock *block = udisks_object_peek_block(object);

        if (!partition || !block ||
            g_strcmp0(udisks_partition_get_table(partition), disk_object_path) != 0)
            continue;

        PartitionManualPart *part = g_new0(PartitionManualPart, 1);
        part->number    = (gint)udisks_partition_get_number(partition);
        part->start_mib = (gint64)(udisks_partition_get_offset(partition) / (1024 * 1024));
        part->size_mib  = (gint64)(udisks_partition_get_size(partition) / (1024 * 1024));
        part->fs        = g_strdup(udisks_block_get_id_type(block));
        part->label     = g_strdup(udisks_block_get_id_label(block));
        part->extended  = udisks_partition_get_is_container(partition);
        part->logical   = udisks_partition_get_is_contained(partition);
        part->kept      = TRUE;
        g_ptr_array_add(parts, part);
    }

    /* 3. En el orden en que ocupan el disco */
    g_ptr_array_sort(parts, disk_part_compare);

    g_list_free_full(objects, g_object_unref);
    g_object_unref(client);

    if (is_gpt_out) *is_gpt_out = is_gpt;
    return parts;
}

/* Carga en el editor las particiones reales del disco. Si el disco no tiene
 * tabla o está vacío, el editor se queda con su propuesta inicial. */
static void load_disk_structure(PeWindow *editor, const gchar *disk_path)
{
    gboolean is_gpt = TRUE;
    GPtrArray *parts = partition_manual_read_disk(disk_path, &is_gpt);

    if (parts->len > 0) {
        PeExistingPart *existing = g_new0(PeExistingPart, parts->len);

        for (guint i = 0; i < parts->len; i++) {
            PartitionManualPart *part = g_ptr_array_index(parts, i);

            existing[i].number    = part->number;
            existing[i].start_mib = part->start_mib;
            existing[i].size_mib  = part->size_mib;
            existing[i].fs        = part->fs;
            existing[i].label     = part->label;
            existing[i].extended  = part->extended;
            existing[i].logical   = part->logical;
        }

        pe_window_load_existing(editor, is_gpt, existing, parts->len);
        g_free(existing);
        LOG_INFO("Editor de particiones: %u particiones leídas de %s", parts->len, disk_path);
    } else {
        LOG_INFO("Editor de particiones: %s no tiene particiones; se usa la propuesta inicial",
                 disk_path);
    }

    g_ptr_array_unref(parts);
}

/* El diseño actual del editor como lista de particiones, o NULL si no hay
 * un diseño instalable (sin partición raíz). Se obtiene del mismo texto que
 * se guarda en variables.sh, así que es exactamente lo que se instalará. */
GPtrArray *partition_manual_get_plan(void)
{
    if (!partition_manual_is_configured())
        return NULL;

    gchar *variables = pe_window_build_variables(g_editor);
    if (!variables) return NULL;

    GPtrArray *plan = g_ptr_array_new_with_free_func(partition_manual_part_free);
    gchar **lines = g_strsplit(variables, "\n", -1);
    gboolean in_parts = FALSE;

    for (gchar **line = lines; *line; line++) {
        if (g_str_has_prefix(*line, "MANUAL_PARTITIONS=(")) {
            in_parts = !g_str_has_suffix(*line, ")");
            continue;
        }
        if (!in_parts) continue;
        if (g_str_has_prefix(*line, ")")) break;

        /*     "numero|tipo|tamano|sistema|montaje|etiqueta|cifrado|grupo|formatear|inicio|origen" */
        gchar *entry = g_strstrip(g_strdup(*line));
        gsize len = strlen(entry);
        if (len >= 2 && entry[0] == '"' && entry[len - 1] == '"') {
            entry[len - 1] = '\0';
            gchar *value = vars_unescape_value(entry + 1);
            gchar **f = g_strsplit(value, "|", -1);

            if (g_strv_length(f) >= 11) {
                PartitionManualPart *part = g_new0(PartitionManualPart, 1);
                part->number    = atoi(f[0]);
                part->extended  = g_strcmp0(f[1], "extended") == 0;
                part->logical   = g_strcmp0(f[1], "logical") == 0;
                part->size_mib  = g_ascii_strtoll(f[2], NULL, 10);
                part->fs        = g_strdup(f[3]);
                part->mount     = g_strdup(g_strcmp0(f[4], "none") == 0 ? "" : f[4]);
                part->label     = g_strdup(f[5]);
                part->encrypted = g_strcmp0(f[6], "yes") == 0;
                part->kept      = g_strcmp0(f[8], "no") == 0;
                part->start_mib = g_ascii_strtoll(f[9], NULL, 10);
                g_ptr_array_add(plan, part);
            }
            g_strfreev(f);
            g_free(value);
        }
        g_free(entry);
    }
    g_strfreev(lines);

    /* El texto contiene las claves de cifrado: borrarlo antes de liberar */
    memset(variables, 0, strlen(variables));
    g_free(variables);
    return plan;
}

/* Quita del texto el bloque del editor y el array PARTITIONS del
 * particionado manual antiguo, si quedara de una versión anterior. */
static void remove_manual_block(GString *content)
{
    gchar **lines = g_strsplit(content->str, "\n", -1);
    GString *result = g_string_sized_new(content->len);
    gboolean in_block = FALSE;
    gboolean in_legacy = FALSE;

    for (int i = 0; lines[i] != NULL; i++) {
        const gchar *line = lines[i];

        if (lines[i + 1] == NULL && line[0] == '\0')
            break;

        if (in_block) {
            if (strcmp(line, BLOCK_END) == 0) in_block = FALSE;
            continue;
        }
        if (in_legacy) {
            if (strchr(line, ')')) in_legacy = FALSE;
            continue;
        }
        if (strcmp(line, BLOCK_BEGIN) == 0) {
            in_block = TRUE;
            continue;
        }
        if (g_str_has_prefix(line, "PARTITIONS=(")) {
            in_legacy = (strchr(line, ')') == NULL);
            continue;
        }

        g_string_append(result, line);
        g_string_append_c(result, '\n');
    }

    g_strfreev(lines);
    g_string_assign(content, result->str);
    g_string_free(result, TRUE);
}

static void apply_remove_block(GString *content, gpointer user_data)
{
    (void)user_data;
    remove_manual_block(content);
}

/* Sustituye el bloque por `user_data` (texto de pe_window_build_variables),
 * colocándolo justo después de PARTITION_MODE. */
static void apply_store_block(GString *content, gpointer user_data)
{
    const gchar *variables = user_data;

    remove_manual_block(content);

    gchar **lines = g_strsplit(content->str, "\n", -1);
    GString *result = g_string_sized_new(content->len + strlen(variables) + 128);
    gboolean inserted = FALSE;

    for (int i = 0; lines[i] != NULL; i++) {
        if (lines[i + 1] == NULL && lines[i][0] == '\0')
            break;

        g_string_append(result, lines[i]);
        g_string_append_c(result, '\n');

        if (!inserted && g_str_has_prefix(lines[i], "PARTITION_MODE=")) {
            g_string_append_printf(result, "%s\n%s%s\n", BLOCK_BEGIN, variables, BLOCK_END);
            inserted = TRUE;
        }
    }

    if (!inserted)
        g_string_append_printf(result, "%s\n%s%s\n", BLOCK_BEGIN, variables, BLOCK_END);

    g_strfreev(lines);
    g_string_assign(content, result->str);
    g_string_free(result, TRUE);
}

/* Refleja el diseño actual en variables.sh: si se puede instalar se guarda
 * el bloque; si tiene algún error se retira (así variables.sh nunca lleva
 * un diseño que el instalador rechazaría). */
static void sync_variables(PeWindow *win)
{
    if (pe_window_is_valid(win)) {
        gchar *variables = pe_window_build_variables(win);
        if (!variables) return;

        vars_update(apply_store_block, variables);
        g_stored = TRUE;

        /* El texto contiene las claves de cifrado: borrarlo antes de liberar */
        memset(variables, 0, strlen(variables));
        g_free(variables);
    } else if (g_stored) {
        vars_update(apply_remove_block, NULL);
        g_stored = FALSE;
    }
}

/* El diseño cambió en el editor */
static void on_editor_changed(PeWindow *win, gpointer user_data)
{
    (void)user_data;

    sync_variables(win);

    if (g_on_changed)
        g_on_changed(g_callback_data);
}

static void on_editor_back(PeWindow *win, gpointer user_data)
{
    (void)win; (void)user_data;

    if (g_on_back)
        g_on_back(g_callback_data);
}

void partition_manual_reset(void)
{
    /* El widget pertenece a la página que lo muestra; aquí solo se olvida */
    if (g_editor) {
        pe_window_set_changed_callback(g_editor, NULL, NULL);
        pe_window_set_back_callback(g_editor, NULL, NULL);
        g_object_remove_weak_pointer(G_OBJECT(g_editor), (gpointer *)&g_editor);
        g_editor = NULL;
    }
    g_clear_pointer(&g_editor_disk, g_free);

    if (g_stored) {
        vars_update(apply_remove_block, NULL);
        g_stored = FALSE;
        LOG_INFO("Diseño de particionado manual descartado");
    }
}

gboolean partition_manual_is_configured(void)
{
    return g_editor != NULL && pe_window_is_valid(g_editor);
}

GtkWidget *partition_manual_get_editor(const gchar *disk_path,
                                       PartitionManualFunc on_changed,
                                       PartitionManualFunc on_back,
                                       gpointer user_data)
{
    if (!disk_path || !*disk_path) return NULL;

    g_on_changed = on_changed;
    g_on_back = on_back;
    g_callback_data = user_data;

    /* Otro disco: el diseño anterior ya no vale */
    if (g_editor && g_strcmp0(g_editor_disk, disk_path) != 0)
        partition_manual_reset();

    if (!g_editor) {
        gint64 total_mib = partition_manual_disk_size_mib(disk_path);
        if (total_mib <= 0) {
            LOG_ERROR("No se pudo obtener el tamaño de %s; no se abre el editor", disk_path);
            return NULL;
        }

        gboolean is_uefi = g_file_test("/sys/firmware/efi", G_FILE_TEST_IS_DIR);

        g_editor = pe_window_new(disk_path, total_mib, is_uefi);
        if (!g_editor) return NULL;

        g_object_add_weak_pointer(G_OBJECT(g_editor), (gpointer *)&g_editor);
        g_editor_disk = g_strdup(disk_path);

        /* Mostrar las particiones que el disco tiene de verdad */
        load_disk_structure(g_editor, disk_path);

        pe_window_set_changed_callback(g_editor, on_editor_changed, NULL);
        pe_window_set_back_callback(g_editor, on_editor_back, NULL);

        /* Reflejar ya el estado inicial (si tiene partición raíz) */
        sync_variables(g_editor);
    }

    return GTK_WIDGET(g_editor);
}

void partition_manual_update_language(void)
{
    if (g_editor)
        pe_window_update_language(g_editor);
}
