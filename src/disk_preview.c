#include "disk_preview.h"
#include "partition_manual.h"
#include "variables_utils.h"
#include "i18n.h"
#include "config.h"
#include <string.h>
#include <stdlib.h>

/* Un tramo del disco: una partición o un hueco libre */
typedef struct {
    gint64   size_mib;
    gchar   *name;      /* "/dev/sda1", "/", "swap"... */
    gchar   *detail;    /* "512 MiB · FAT32" */
    GdkRGBA  color;
    gboolean free_space;
} DiskSegment;

static void disk_segment_free(gpointer data)
{
    DiskSegment *seg = data;
    g_free(seg->name);
    g_free(seg->detail);
    g_free(seg);
}

/* ---- Colores ----------------------------------------------------------- */

static GdkRGBA rgb(guint hex)
{
    GdkRGBA c = { ((hex >> 16) & 0xff) / 255.0, ((hex >> 8) & 0xff) / 255.0,
                  (hex & 0xff) / 255.0, 1.0 };
    return c;
}

#define COLOR_FREE  0x5e5c64
#define COLOR_BOOT  0xc01c28
#define COLOR_SWAP  0x9141ac
#define COLOR_ROOT  0xe5a50a
#define COLOR_HOME  0x3584e4

/* Color de una partición: por su función si se conoce el punto de montaje,
 * si no por su sistema de archivos. */
static GdkRGBA segment_color(const gchar *mount, const gchar *fs, guint index)
{
    static const guint others[] = { 0x26a269, 0x1c71d8, 0xa51d2d, 0x865e3c, 0x2190a4, 0x813d9c };

    if (mount && *mount) {
        if (g_strcmp0(mount, "/") == 0)          return rgb(COLOR_ROOT);
        if (g_strcmp0(mount, "/home") == 0)      return rgb(COLOR_HOME);
        if (g_str_has_prefix(mount, "/boot"))    return rgb(COLOR_BOOT);
    }
    if (fs && *fs) {
        if (g_strcmp0(fs, "swap") == 0)                                   return rgb(COLOR_SWAP);
        if (g_strcmp0(fs, "vfat") == 0 || g_strcmp0(fs, "fat32") == 0)    return rgb(COLOR_BOOT);
        if (g_strcmp0(fs, "ntfs") == 0)                                   return rgb(0x2190a4);
        if (g_strcmp0(fs, "btrfs") == 0)                                  return rgb(0xe66100);
        if (g_strcmp0(fs, "ext4") == 0)                                   return rgb(0x1c71d8);
        if (g_strcmp0(fs, "xfs") == 0)                                    return rgb(0x26a269);
    }
    return rgb(others[index % G_N_ELEMENTS(others)]);
}

/* ---- Textos ------------------------------------------------------------ */

static gchar *format_size(gint64 mib)
{
    if (mib >= 1024 * 1024)
        return g_strdup_printf("%.2f TiB", mib / (1024.0 * 1024.0));
    if (mib >= 1024)
        return g_strdup_printf("%.1f GiB", mib / 1024.0);
    return g_strdup_printf("%" G_GINT64_FORMAT " MiB", mib);
}

static const gchar *fs_display_name(const gchar *fs)
{
    static const struct { const gchar *id, *name; } names[] = {
        { "vfat", "FAT32" }, { "fat32", "FAT32" }, { "ext4", "ext4" }, { "ext3", "ext3" },
        { "ext2", "ext2" }, { "btrfs", "Btrfs" }, { "xfs", "XFS" }, { "ntfs", "NTFS" },
        { "exfat", "exFAT" }, { "swap", "swap" }, { "lvm", "LVM" },
        { "LVM2_member", "LVM" }, { "crypto_LUKS", "LUKS" },
    };
    if (!fs || !*fs || g_strcmp0(fs, "unknown") == 0 || g_strcmp0(fs, "none") == 0)
        return NULL;
    for (guint i = 0; i < G_N_ELEMENTS(names); i++)
        if (g_strcmp0(fs, names[i].id) == 0)
            return names[i].name;
    return fs;
}

/* "/dev/sda" + 3 -> "/dev/sda3"; "/dev/nvme0n1" + 1 -> "/dev/nvme0n1p1" */
static gchar *partition_device(const gchar *disk_path, gint number)
{
    gsize len = strlen(disk_path);
    gboolean ends_in_digit = len > 0 && g_ascii_isdigit(disk_path[len - 1]);
    return g_strdup_printf("%s%s%d", disk_path, ends_in_digit ? "p" : "", number);
}

static void add_segment(GPtrArray *segments, gint64 size_mib, const gchar *name,
                        const gchar *fs_name, const gchar *note, GdkRGBA color)
{
    if (size_mib <= 0) return;

    DiskSegment *seg = g_new0(DiskSegment, 1);
    g_autofree gchar *size = format_size(size_mib);
    GString *detail = g_string_new(size);
    if (fs_name) g_string_append_printf(detail, " · %s", fs_name);
    if (note)    g_string_append_printf(detail, " · %s", note);

    seg->size_mib = size_mib;
    seg->name = g_strdup(name);
    seg->detail = g_string_free(detail, FALSE);
    seg->color = color;
    g_ptr_array_add(segments, seg);
}

/* Un hueco solo se muestra si es apreciable (los de alineación no) */
#define MIN_FREE_MIB 16

static void add_free(GPtrArray *segments, gint64 size_mib)
{
    if (size_mib < MIN_FREE_MIB) return;

    add_segment(segments, size_mib, i18n_t("Espacio libre"), NULL, NULL, rgb(COLOR_FREE));
    DiskSegment *seg = g_ptr_array_index(segments, segments->len - 1);
    seg->free_space = TRUE;
}

/* ---- Cálculo de los tramos --------------------------------------------- */

/* Convierte una lista de particiones en tramos, con los huecos entre ellas.
 * `planned` distingue el diseño futuro (se nombra por punto de montaje) del
 * estado actual (se nombra por dispositivo). */
static GPtrArray *segments_from_parts(GPtrArray *parts, const gchar *disk_path,
                                      gint64 disk_mib, gboolean planned)
{
    GPtrArray *segments = g_ptr_array_new_with_free_func(disk_segment_free);
    gint64 pos = 0;
    guint index = 0;

    for (guint i = 0; parts && i < parts->len; i++) {
        PartitionManualPart *part = g_ptr_array_index(parts, i);

        // La extendida es solo el contenedor: se dibujan sus lógicas
        if (part->extended) continue;

        add_free(segments, part->start_mib - pos);

        g_autofree gchar *device = partition_device(disk_path, part->number);
        g_autofree gchar *name = NULL;
        const gchar *note = NULL;

        if (planned) {
            if (part->mount && *part->mount)
                name = g_strdup(part->mount);
            else if (g_strcmp0(part->fs, "swap") == 0)
                name = g_strdup("swap");
            else
                name = g_strdup(device);
            if (part->kept)           note = i18n_t("se conserva");
            else if (part->encrypted) note = i18n_t("cifrada");
        } else if (part->label && *part->label) {
            name = g_strdup_printf("%s (%s)", device, part->label);
        } else {
            name = g_strdup(device);
        }

        add_segment(segments, part->size_mib, name, fs_display_name(part->fs), note,
                    segment_color(planned ? part->mount : NULL, part->fs, index++));
        pos = MAX(pos, part->start_mib + part->size_mib);
    }

    if (segments->len == 0)
        add_free(segments, disk_mib > 0 ? disk_mib : MIN_FREE_MIB);
    else
        add_free(segments, disk_mib - pos);

    return segments;
}

/* Tamaño de la partición de swap del modo automático, en MiB: el mismo
 * cálculo que hace _auto_calc_swap en config_disk.sh. */
static gint64 auto_swap_mib(void)
{
    g_autofree gchar *type = vars_get("SWAP_TYPE");

    if (g_strcmp0(type, "custom") == 0) {
        g_autofree gchar *custom = vars_get("SWAP_CUSTOM_SIZE");
        return (custom ? g_ascii_strtoll(custom, NULL, 10) : 0) * 1024;
    }
    if (g_strcmp0(type, "half") != 0 && g_strcmp0(type, "equal") != 0)
        return 0;   /* zram, none o desconocido: sin partición */

    gint64 ram_mib = 0;
    g_autofree gchar *meminfo = NULL;
    if (g_file_get_contents("/proc/meminfo", &meminfo, NULL, NULL)) {
        const gchar *line = strstr(meminfo, "MemTotal:");
        if (line)
            ram_mib = g_ascii_strtoll(line + strlen("MemTotal:"), NULL, 10) / 1024;
    }
    // Redondear al GB superior si la fracción es >= 512 MiB y hay >= 3,5 GB
    if (ram_mib >= 3584 && ram_mib % 1024 >= 512)
        ram_mib = (ram_mib / 1024 + 1) * 1024;

    return g_strcmp0(type, "half") == 0 ? ram_mib / 2 : ram_mib;
}

/* Tramos que dejará el particionado automático: mismo reparto que
 * partition_auto en config_disk.sh. */
static GPtrArray *segments_for_auto(gint64 disk_mib)
{
    GPtrArray *segments = g_ptr_array_new_with_free_func(disk_segment_free);
    g_autofree gchar *fs = vars_get("FILESYSTEM_TYPE");
    g_autofree gchar *home = vars_get("HOME_PARTITION");
    g_autofree gchar *root_size = vars_get("ROOT_SIZE");
    g_autofree gchar *encryption = vars_get("ENCRYPTION");

    const gchar *fs_name = fs_display_name(fs && *fs ? fs : "ext4");
    gboolean is_uefi = g_file_test("/sys/firmware/efi", G_FILE_TEST_IS_DIR);
    gboolean encrypted = g_strcmp0(encryption, "true") == 0;
    gboolean separate_home = g_strcmp0(home, "partition") == 0;
    const gchar *note = encrypted ? i18n_t("cifrada") : NULL;

    gint64 boot_mib = (is_uefi || encrypted) ? 512 : 0;   /* EFI, o /boot si va cifrado */
    gint64 swap_mib = auto_swap_mib();
    gint64 remaining = disk_mib - 1 - boot_mib;           /* 1 MiB de alineación */

    if (boot_mib > 0)
        add_segment(segments, boot_mib, "/boot", is_uefi ? "FAT32" : "ext4", NULL, rgb(COLOR_BOOT));

    swap_mib = CLAMP(swap_mib, 0, MAX(remaining, 0));
    add_segment(segments, swap_mib, "swap", NULL, note, rgb(COLOR_SWAP));
    remaining -= swap_mib;

    if (separate_home) {
        gint64 root_mib = (root_size ? g_ascii_strtoll(root_size, NULL, 10) : 0) * 1024;
        root_mib = CLAMP(root_mib, 0, MAX(remaining, 0));
        add_segment(segments, root_mib, "/", fs_name, note, rgb(COLOR_ROOT));
        add_segment(segments, remaining - root_mib, "/home", fs_name, note, rgb(COLOR_HOME));
    } else {
        add_segment(segments, remaining, "/", fs_name, note, rgb(COLOR_ROOT));
    }
    return segments;
}

/* ---- Widgets ----------------------------------------------------------- */

#define BAR_HEIGHT 26
#define BAR_RADIUS 6.0

static void bar_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data)
{
    GPtrArray *segments = g_object_get_data(G_OBJECT(area), "segments");
    if (!segments || segments->len == 0 || width <= 0) return;

    gint64 total = 0;
    for (guint i = 0; i < segments->len; i++)
        total += ((DiskSegment *)g_ptr_array_index(segments, i))->size_mib;
    if (total <= 0) return;

    // Recorte redondeado para toda la barra
    double r = MIN(BAR_RADIUS, height / 2.0);
    cairo_new_sub_path(cr);
    cairo_arc(cr, width - r, r, r, -G_PI / 2, 0);
    cairo_arc(cr, width - r, height - r, r, 0, G_PI / 2);
    cairo_arc(cr, r, height - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, r, r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
    cairo_clip(cr);

    // Cada tramo ocupa su proporción, con un mínimo para que los pequeños
    // (la partición de arranque en un disco grande) sigan viéndose.
    const double min_px = 6.0;
    double extra = 0, flexible = 0;
    for (guint i = 0; i < segments->len; i++) {
        double w = (double)((DiskSegment *)g_ptr_array_index(segments, i))->size_mib / total * width;
        if (w < min_px) extra += min_px - w; else flexible += w;
    }

    double x = 0;
    for (guint i = 0; i < segments->len; i++) {
        DiskSegment *seg = g_ptr_array_index(segments, i);
        double w = (double)seg->size_mib / total * width;
        if (w < min_px) w = min_px;
        else if (flexible > 0) w -= extra * (w / flexible);

        gdk_cairo_set_source_rgba(cr, &seg->color);
        cairo_rectangle(cr, x, 0, i == segments->len - 1 ? width - x : w, height);
        cairo_fill(cr);
        x += w;
    }
}

/* Cuadro de color de la leyenda */
static void swatch_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height, gpointer user_data)
{
    GdkRGBA *color = g_object_get_data(G_OBJECT(area), "color");
    if (!color) return;
    gdk_cairo_set_source_rgba(cr, color);
    cairo_rectangle(cr, 0, 0, width, height);
    cairo_fill(cr);
}

static GtkWidget *legend_item_new(const DiskSegment *seg)
{
    GtkWidget *item = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);

    GtkWidget *swatch = gtk_drawing_area_new();
    gtk_widget_set_size_request(swatch, 12, 12);
    gtk_widget_set_valign(swatch, GTK_ALIGN_START);
    gtk_widget_set_margin_top(swatch, 4);
    g_object_set_data_full(G_OBJECT(swatch), "color", gdk_rgba_copy(&seg->color),
                           (GDestroyNotify)gdk_rgba_free);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(swatch), swatch_draw, NULL, NULL);
    gtk_box_append(GTK_BOX(item), swatch);

    GtkWidget *texts = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *name = gtk_label_new(seg->name);
    gtk_label_set_xalign(GTK_LABEL(name), 0);
    gtk_box_append(GTK_BOX(texts), name);

    GtkWidget *detail = gtk_label_new(seg->detail);
    gtk_label_set_xalign(GTK_LABEL(detail), 0);
    gtk_widget_add_css_class(detail, "dim-label");
    gtk_widget_add_css_class(detail, "caption");
    gtk_box_append(GTK_BOX(texts), detail);

    gtk_box_append(GTK_BOX(item), texts);
    return item;
}

/* Una sección: título ("Ahora"), barra y leyenda */
typedef struct {
    GtkWidget *title;
    GtkWidget *bar;
    GtkWidget *legend;
} PreviewSection;

typedef struct {
    PreviewSection now;
    PreviewSection after;
} PreviewData;

static void section_build(PreviewSection *section, GtkWidget *parent)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);

    section->title = gtk_label_new(NULL);
    gtk_label_set_xalign(GTK_LABEL(section->title), 0);
    gtk_widget_add_css_class(section->title, "heading");
    gtk_box_append(GTK_BOX(box), section->title);

    section->bar = gtk_drawing_area_new();
    gtk_widget_set_size_request(section->bar, -1, BAR_HEIGHT);
    gtk_widget_set_hexpand(section->bar, TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(section->bar), bar_draw, NULL, NULL);
    gtk_box_append(GTK_BOX(box), section->bar);

    section->legend = gtk_flow_box_new();
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(section->legend), GTK_SELECTION_NONE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(section->legend), 6);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(section->legend), 18);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(section->legend), 4);
    gtk_widget_set_halign(section->legend, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(box), section->legend);

    gtk_box_append(GTK_BOX(parent), box);
}

/* Toma posesión de `segments`. */
static void section_set(PreviewSection *section, const gchar *title, GPtrArray *segments)
{
    gtk_label_set_text(GTK_LABEL(section->title), title);

    gtk_flow_box_remove_all(GTK_FLOW_BOX(section->legend));
    for (guint i = 0; i < segments->len; i++) {
        GtkWidget *item = legend_item_new(g_ptr_array_index(segments, i));
        gtk_flow_box_append(GTK_FLOW_BOX(section->legend), item);
        // El contenedor que crea GtkFlowBox no debe poder recibir el foco
        gtk_widget_set_focusable(gtk_widget_get_parent(item), FALSE);
    }

    g_object_set_data_full(G_OBJECT(section->bar), "segments", segments,
                           (GDestroyNotify)g_ptr_array_unref);
    gtk_widget_queue_draw(section->bar);
}

GtkWidget *disk_preview_new(void)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 16);
    gtk_widget_set_margin_top(box, 12);
    gtk_widget_set_margin_bottom(box, 14);
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);

    PreviewData *data = g_new0(PreviewData, 1);
    section_build(&data->now, box);
    section_build(&data->after, box);
    g_object_set_data_full(G_OBJECT(box), "disk-preview", data, g_free);

    return box;
}

void disk_preview_update(GtkWidget *preview, const gchar *disk_path)
{
    PreviewData *data = preview ? g_object_get_data(G_OBJECT(preview), "disk-preview") : NULL;
    if (!data) return;

    gboolean has_disk = disk_path && *disk_path;
    gint64 disk_mib = has_disk ? partition_manual_disk_size_mib(disk_path) : 0;

    // Ahora: lo que hay en el disco
    GPtrArray *current = has_disk ? partition_manual_read_disk(disk_path, NULL) : NULL;
    section_set(&data->now, i18n_t("Ahora"),
                segments_from_parts(current, has_disk ? disk_path : "", disk_mib, FALSE));
    g_clear_pointer(&current, g_ptr_array_unref);

    // Después: según el modo de particionado elegido
    g_autofree gchar *mode = vars_get("PARTITION_MODE");
    GPtrArray *after = NULL;

    if (g_strcmp0(mode, "manual") == 0) {
        GPtrArray *plan = partition_manual_get_plan();
        if (plan) {
            after = segments_from_parts(plan, has_disk ? disk_path : "", disk_mib, TRUE);
            g_ptr_array_unref(plan);
        }
    } else if (disk_mib > 0) {
        after = segments_for_auto(disk_mib);
    }

    if (!after)
        after = g_ptr_array_new_with_free_func(disk_segment_free);
    section_set(&data->after, i18n_t("Después de instalar"), after);
}
