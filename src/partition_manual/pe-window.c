#include "pe-window.h"
#include "pe-partition-bar.h"
#include "variables_utils.h"
#include "i18n.h"

/* Texto en el idioma actual de la aplicación (la clave es el texto en español). */
#define T(text) i18n_lookup (text)

#include <string.h>

/*
 * Editor de particiones en memoria sobre el disco elegido en el instalador.
 * NO se accede al dispositivo ni se escribe nada en él: todo vive en la
 * lista de filas (PartRow) de la ventana. El diseño se exporta como
 * variables bash (pe_window_build_variables) para que los scripts de
 * instalación lo apliquen después.
 *
 * Modelo (ver README.md):
 *
 *   Disco (vda)
 *    ├─ Partición normal            (ROW_PART)
 *    ├─ Partición "LVM PV"          (ROW_PART con fs = LVM PV)  ← volumen físico
 *    └─ ...
 *   Grupo de volúmenes "vg0"        (ROW_VG)  = suma de sus volúmenes físicos
 *    ├─ Volumen lógico              (ROW_LV)
 *    └─ ...
 *
 *   - La barra y la leyenda solo muestran el disco (ROW_PART).
 *   - Los volúmenes lógicos consumen el espacio del grupo, no el del disco.
 */

/* Tamaño del disco en MiB (lo fija pe_window_new). */
#define TOTAL_MIB (win->total_mib)

enum
{
  COL_NAME,
  COL_FS,
  COL_MOUNT,
  COL_LABEL,
  COL_SIZE,
  COL_ENC,
  N_COLS
};

static const char *const COL_TITLES[N_COLS] = {
  "Nombre", "Sistema de archivos", "Punto de montaje", "Etiqueta", "Tamaño", "Encriptación"
};

/* Los 4 primeros son los válidos para un volumen lógico (mismo índice que
 * el enum), por eso LV_FS_NAMES es un prefijo de FS_NAMES. */
static const char *const FS_NAMES[] = {
  "ext4", "btrfs", "xfs", "SWAP", "FAT32", "NTFS", "LVM PV", NULL
};
static const char *const LV_FS_NAMES[] = {
  "ext4", "btrfs", "xfs", "SWAP", NULL
};
enum { FS_EXT4 = 0, FS_BTRFS, FS_XFS, FS_SWAP, FS_FAT32, FS_NTFS, FS_LVM };

/* Igual: /boot y /boot/efi van al final y no existen para volúmenes lógicos. */
static const char *const MOUNT_NAMES[] = {
  "Ninguno", "/", "/home", "/var", "/opt", "/srv", "/tmp", "/boot", "/boot/efi", NULL
};
static const char *const LV_MOUNT_NAMES[] = {
  "Ninguno", "/", "/home", "/var", "/opt", "/srv", "/tmp", NULL
};
#define MOUNT_NONE 0
#define MOUNT_BOOT 7
#define MOUNT_EFI  8

/* Etiqueta automática según el punto de montaje (mismo orden que
 * MOUNT_NAMES). Siempre en minúsculas. */
static const char *const MOUNT_LABELS[] = {
  "", "root", "home", "var", "opt", "srv", "tmp", "boot", "efi", NULL
};

/* Paso (MiB) al que se ajusta el tamaño al arrastrar con el mouse. */
#define RESIZE_STEP_MIB 64

static const char *const UNIT_NAMES[] = { "MiB", "GiB", NULL };

static const GdkRGBA PALETTE[] = {
  { 0.647, 0.114, 0.176, 1.0 },  /* rojo     */
  { 0.906, 0.647, 0.024, 1.0 },  /* naranja  */
  { 0.949, 0.729, 0.741, 1.0 },  /* rosa     */
  { 0.973, 0.898, 0.545, 1.0 },  /* amarillo */
  { 0.553, 0.745, 0.949, 1.0 },  /* celeste  */
  { 0.553, 0.851, 0.604, 1.0 },  /* verde    */
  { 0.749, 0.604, 0.902, 1.0 },  /* violeta  */
  { 0.451, 0.800, 0.800, 1.0 },  /* turquesa */
};

static const GdkRGBA FREE_COLOR = { 0.30, 0.30, 0.33, 1.0 };

/* --------------------------------------------------------------------- *
 * Tipos
 * --------------------------------------------------------------------- */

typedef struct _PartRow PartRow;

typedef enum
{
  ROW_PART,   /* partición del disco (puede ser un volumen físico LVM) */
  ROW_VG,     /* cabecera de un grupo de volúmenes                      */
  ROW_LV      /* volumen lógico dentro de un grupo                      */
} RowKind;

typedef enum
{
  ENC_OFF,
  ENC_OK,
  ENC_BAD
} EncState;

typedef enum
{
  TABLE_GPT,
  TABLE_MBR
} TableType;

/* Máximo de particiones primarias en una tabla MBR. */
#define MBR_MAX_PARTS 4

/* Foto del estado completo, para "Deshacer cambio". */
typedef struct _Snapshot Snapshot;

/* Máximo de pasos que recuerda "Deshacer cambio". */
#define UNDO_LIMIT 100

struct _PeWindow
{
  AdwBin parent_instance;

  /* Disco sobre el que se diseña la tabla */
  char          *disk_path;   /* p. ej. "/dev/sda" */
  gint64         total_mib;   /* tamaño del disco en MiB */
  gboolean       is_uefi;     /* el equipo arrancó en modo UEFI */

  /* Segmentos de la barra, en orden: la partición de cada uno (NULL si es
   * espacio libre) y, para los libres, la partición que tienen detrás
   * (NULL = el espacio libre del final del disco). */
  GPtrArray     *seg_rows;
  GPtrArray     *seg_gap_owner;
  PartRow       *left_drag_row;   /* partición cuyo borde izquierdo se arrastra */
  PartRow       *menu_gap_owner;  /* hueco sobre el que se abrió el menú */

  /* Estructura real del disco (pe_window_load_existing). 0 = no se cargó
   * ninguna: el diseño parte de una propuesta y siempre recrea la tabla. */
  guint          n_existing;
  TableType      orig_table_type;
  GArray        *orig_numbers;    /* int: números de las particiones del disco */

  /* Integración con el instalador */
  GtkButton     *back_button;
  PeWindowFunc   changed_callback;   /* el diseño cambió */
  gpointer       changed_user_data;
  PeWindowFunc   back_callback;      /* se pulsó "volver" */
  gpointer       back_user_data;

  /* template children */
  AdwToastOverlay *toast_overlay;
  AdwBanner     *banner;
  GtkLabel      *disk_title_label;
  GtkLabel      *table_label;
  GtkButton     *undo_button;
  GtkButton     *new_table_button;
  GtkButton     *add_button;
  GtkButton     *add_ext_button;
  GtkButton     *del_button;
  GtkButton     *add_vg_button;
  GtkButton     *del_vg_button;
  PartitionBar  *partition_bar;
  GtkFlowBox    *legend_box;
  GtkBox        *header_box;
  GtkListBox    *list_box;

  GtkSizeGroup  *col_groups[N_COLS];
  GtkWidget     *col_titles[N_COLS];   /* títulos de columna (para traducir) */
  GtkWidget     *placeholder;          /* "Sin particiones" */
  GPtrArray     *rows;       /* PartRow*, en orden de creación */
  guint          updating;   /* > 0: ignorar señales de los widgets */
  gint64         next_seq;
  guint          next_vg_id;
  PartRow       *drag_row;   /* partición que se está arrastrando */
  TableType      table_type; /* tabla de particiones del disco */

  /* Deshacer: pila de fotos del estado anterior a cada cambio. */
  GPtrArray     *undo_stack;     /* Snapshot* */
  const char    *undo_key;       /* para fusionar ediciones seguidas */
  gpointer       undo_owner;
  Snapshot      *drag_snapshot;  /* estado previo a un arrastre de la barra */
};

G_DEFINE_FINAL_TYPE (PeWindow, pe_window, ADW_TYPE_BIN)

struct _PartRow
{
  PeWindow  *win;
  RowKind    kind;
  guint      id;        /* identificador único (lo usa la barra) */
  GtkWidget *list_row;
  gint64     sort_key;
  gint64     new_key;

  guint   fs;
  guint   mount;
  gint64  size_mib;
  guint   unit;        /* 0 = MiB, 1 = GiB */
  char   *label;
  GdkRGBA color;

  /* Solo MBR: la extendida es un contenedor (sin sistema de archivos);
   * las lógicas viven dentro de ella y no consumen espacio del disco. */
  gboolean extended;
  gboolean logical;
  GtkWidget *handle;   /* asa para arrastrar (solo ROW_PART/ROW_LV) */

  /* Espacio libre (MiB) que queda justo ANTES de esta partición en el
   * disco. Solo particiones primarias y la extendida; las lógicas van
   * seguidas dentro de la extendida. */
  gint64   gap_mib;
  gint64   orig_gap_mib;    /* hueco original (particiones existentes) */
  gint64   orig_start_mib;  /* dónde empezaba en el disco al cargarla   */

  /* Partición que YA existe en el disco (cargada con
   * pe_window_load_existing). Mientras la estructura del disco no cambie,
   * se puede conservar tal cual (sin formatear). */
  gboolean existing;
  guint    orig_index;      /* posición original en el disco (0, 1, ...) */
  int      orig_number;     /* número real de partición (sda3 -> 3)      */
  gint64   orig_size_mib;
  guint    orig_fs;         /* sistema original, como índice de FS_NAMES */
  gboolean orig_fs_known;   /* FALSE: sistema que el editor no maneja    */
  char    *orig_fs_name;    /* nombre real ("vfat", "exfat", ""...)      */
  gboolean orig_extended;
  gboolean orig_logical;
  gboolean format;          /* el usuario pidió formatearla              */
  GtkWidget *format_check;

  /* ROW_VG: id propio. ROW_LV: grupo al que pertenece.
   * ROW_PART con fs LVM PV: grupo al que pertenece (0 = libre). */
  guint   vg_id;
  char   *vg_name;     /* solo ROW_VG */

  /* cifrado (ROW_PART y ROW_LV) */
  gboolean encrypted;
  char    *password;
  char    *confirm;

  GtkWidget *name_label;
  GtkWidget *stacks[N_COLS];

  /* modo "vista" */
  GtkWidget *fs_view;
  GtkWidget *mount_view;
  GtkWidget *size_view;
  GtkWidget *label_view;
  GtkWidget *enc_view;

  /* modo "edición" (fila seleccionada) */
  GtkWidget *fs_drop;
  GtkWidget *mount_drop;
  GtkWidget *spin;
  GtkWidget *unit_drop;
  GtkWidget *entry;
  GtkWidget *enc_button;
  GtkWidget *enc_content;
  GtkWidget *enc_switch;
  GtkWidget *pw_entry;
  GtkWidget *confirm_entry;
  GtkWidget *enc_status;

  /* ROW_VG */
  GtkWidget *vg_entry;
  GtkWidget *vg_pv_button;
  GtkWidget *vg_pv_box;
  GtkWidget *vg_info;
  GtkWidget *vg_add_lv;
};

static void window_refresh        (PeWindow *win);
static void window_sync_selection (PeWindow *win);
static void window_request_delete_vg (PeWindow *win);
static void window_push_undo      (PeWindow *win, const char *key, gpointer owner);
static void window_pop_undo       (PeWindow *win);
static const char *window_save_problem (PeWindow *win);
static void on_format_toggled (GtkCheckButton *check, PartRow *row);

/* El editor es un widget incrustado: los diálogos y el foco pertenecen a la
 * ventana que lo contiene. */
static GtkWindow *
window_toplevel (PeWindow *win)
{
  GtkRoot *root = gtk_widget_get_root (GTK_WIDGET (win));

  return GTK_IS_WINDOW (root) ? GTK_WINDOW (root) : NULL;
}

/* --------------------------------------------------------------------- *
 * Utilidades
 * --------------------------------------------------------------------- */

static void
wipe_string (char *s)
{
  volatile char *p = s;

  if (s == NULL)
    return;

  while (*p != '\0')
    {
      *p = '\0';
      p++;
    }
}

static void
row_set_secret (char **slot, const char *value)
{
  wipe_string (*slot);
  g_free (*slot);
  *slot = g_strdup (value);
}

static void
part_row_free (gpointer data)
{
  PartRow *row = data;

  g_free (row->label);
  g_free (row->vg_name);
  g_free (row->orig_fs_name);
  wipe_string (row->password);
  wipe_string (row->confirm);
  g_free (row->password);
  g_free (row->confirm);
  g_free (row);
}

static guint
index_of (const char *const *names, const char *value)
{
  for (guint i = 0; names[i] != NULL; i++)
    if (strcmp (names[i], value) == 0)
      return i;

  return 0;
}

/* Nombre de la partición `number` del disco: "sda1", "nvme0n1p1"...
 * (los discos cuyo nombre acaba en dígito llevan una "p" antes del número). */
static char *
part_device_name (PeWindow *win, int number)
{
  g_autofree char *disk = g_path_get_basename (win->disk_path != NULL ? win->disk_path : "disco");
  gsize len = strlen (disk);
  gboolean needs_p = len > 0 && g_ascii_isdigit (disk[len - 1]);

  return g_strdup_printf ("%s%s%d", disk, needs_p ? "p" : "", number);
}

/* TRUE si las particiones del diseño son exactamente las que ya hay en el
 * disco (mismas, en el mismo orden y con el mismo tamaño). En ese caso no
 * hace falta recrear la tabla y las particiones se pueden conservar. */
static gboolean
window_structure_unchanged (PeWindow *win)
{
  guint k = 0;

  if (win->n_existing == 0 || win->rows == NULL ||
      win->table_type != win->orig_table_type)
    return FALSE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_PART)
        continue;

      if (!row->existing || row->orig_index != k ||
          row->size_mib != row->orig_size_mib ||
          row->gap_mib != row->orig_gap_mib ||
          row->extended != row->orig_extended ||
          row->logical != row->orig_logical)
        return FALSE;
      k++;
    }

  return k == win->n_existing;
}

static gint64   logical_offset_mib (PeWindow *win, PartRow *target);
static PartRow *window_extended    (PeWindow *win);

/* Posición (MiB) donde empieza una partición en el diseño actual. */
static gint64
row_start_mib (PartRow *row)
{
  PeWindow *win = row->win;
  gint64 pos = 0;

  if (row->logical)
    {
      PartRow *ext = window_extended (win);

      return (ext != NULL ? row_start_mib (ext) : 0) + logical_offset_mib (win, row);
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->kind != ROW_PART || other->logical)
        continue;
      if (other == row)
        return pos + other->gap_mib;
      pos += other->gap_mib + other->size_mib;
    }

  return pos;
}

/* TRUE si esta partición es una de las que ya hay en el disco y sigue en
 * su sitio: empieza donde empezaba y no es más pequeña (puede haber
 * crecido hacia la derecha, lo que no toca sus datos). Una partición así
 * se puede conservar aunque se cambien, creen o borren otras. */
static gboolean
row_preserved (PartRow *row)
{
  PeWindow *win = row->win;

  if (row->kind != ROW_PART || !row->existing ||
      win->table_type != win->orig_table_type ||
      row->extended != row->orig_extended ||
      row->logical != row->orig_logical)
    return FALSE;

  /* Una lógica solo se conserva si su extendida también */
  if (row->logical)
    {
      PartRow *ext = window_extended (win);

      if (ext == NULL || !row_preserved (ext))
        return FALSE;
    }

  return row_start_mib (row) == row->orig_start_mib &&
         row->size_mib >= row->orig_size_mib;
}

/* Cuántas particiones del disco se conservan en su sitio. */
static guint
window_n_preserved (PeWindow *win)
{
  guint n = 0;

  for (guint i = 0; win->rows != NULL && i < win->rows->len; i++)
    if (row_preserved (g_ptr_array_index (win->rows, i)))
      n++;

  return n;
}

/* TRUE si al instalar esta partición se formatea (se pierden sus datos). */
static gboolean
row_will_format (PartRow *row)
{
  if (!row_preserved (row))
    return TRUE;

  return row->format || row->encrypted ||
         (row->orig_fs_known && row->fs != row->orig_fs);
}

static void
window_toast (PeWindow *win, const char *message)
{
  g_autofree char *escaped = g_markup_escape_text (message, -1);

  adw_toast_overlay_add_toast (win->toast_overlay, adw_toast_new (escaped));
}

/* Etiqueta automática para una combinación de sistema de archivos y
 * punto de montaje ("" si no corresponde ninguna). */
static const char *
auto_label (guint fs, guint mount)
{
  if (fs == FS_SWAP)
    return "swap";
  if (fs == FS_LVM)
    return "";

  return MOUNT_LABELS[mount];
}

/* Aplica la etiqueta automática tras cambiar fs/montaje.
 * - Si hay etiqueta automática nueva, reemplaza a la actual.
 * - Si no la hay (p. ej. "Ninguno"), solo se borra la etiqueta cuando era
 *   la automática anterior; una etiqueta personalizada se conserva. */
static void
row_apply_auto_label (PartRow *row, guint prev_fs, guint prev_mount)
{
  const char *new_label = auto_label (row->fs, row->mount);
  const char *old_auto  = auto_label (prev_fs, prev_mount);

  if (new_label[0] != '\0')
    {
      g_free (row->label);
      row->label = g_strdup (new_label);
    }
  else if (g_strcmp0 (row->label, old_auto) == 0)
    {
      g_free (row->label);
      row->label = g_strdup ("");
    }
}

static double
unit_factor (guint unit)
{
  return unit == 1 ? 1024.0 : 1.0;
}

static char *
format_size (gint64 mib)
{
  if (mib >= 1024)
    return g_strdup_printf ("%.2f GiB", mib / 1024.0);

  return g_strdup_printf ("%" G_GINT64_FORMAT " MiB", mib);
}

/* --- consultas sobre el modelo ---------------------------------------- */

/* Tamaño comercial (1 GB = 1000^3 bytes): "240 GB", "2 TB". Solo para
 * mostrar el disco; las particiones se manejan siempre en MiB/GiB. */
static char *
format_decimal_size (gint64 mib)
{
  double gb = (double) mib * 1048576.0 / 1e9;
  double tb, nearest, diff;

  if (gb < 1000.0)
    return g_strdup_printf ("%.0f GB", gb);

  tb = gb / 1000.0;
  nearest = (double) (gint64) (tb + 0.5);
  diff = tb > nearest ? tb - nearest : nearest - tb;

  return diff < 0.05 ? g_strdup_printf ("%.0f TB", nearest)
                     : g_strdup_printf ("%.1f TB", tb);
}

static PartRow *
window_selected_row (PeWindow *win)
{
  GtkListBoxRow *sel = gtk_list_box_get_selected_row (win->list_box);

  return sel != NULL ? g_object_get_data (G_OBJECT (sel), "pe-row") : NULL;
}

static PartRow *
window_find_vg (PeWindow *win, guint vg_id)
{
  if (vg_id == 0)
    return NULL;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG && row->vg_id == vg_id)
        return row;
    }

  return NULL;
}

static PartRow *
window_find_by_id (PeWindow *win, guint id)
{
  if (id == 0)
    return NULL;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->id == id)
        return row;
    }

  return NULL;
}

/* Primer grupo de volúmenes (la interfaz admite uno solo). */
static PartRow *
window_first_vg (PeWindow *win)
{
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG)
        return row;
    }

  return NULL;
}

/* Posición (MiB) donde empieza un volumen físico dentro del espacio del grupo. */
static gint64
pv_offset_mib (PeWindow *win, PartRow *pv)
{
  gint64 start = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == pv)
        break;
      if (other->kind == ROW_PART && other->fs == FS_LVM && other->vg_id == pv->vg_id)
        start += other->size_mib;
    }

  return start;
}

/* Posición (MiB) donde empieza un volumen lógico dentro de su grupo. */
static gint64
lv_offset_mib (PeWindow *win, PartRow *lv)
{
  gint64 start = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == lv)
        break;
      if (other->kind == ROW_LV && other->vg_id == lv->vg_id)
        start += other->size_mib;
    }

  return start;
}

static PartRow *
window_last_lv (PeWindow *win, guint vg_id)
{
  PartRow *last = NULL;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_LV && row->vg_id == vg_id)
        last = row;
    }

  return last;
}

static int
window_part_index (PeWindow *win, PartRow *target)
{
  int n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_PART || row->logical)
        continue;
      if (row == target)
        return n;
      n++;
    }

  return -1;
}

static PartRow *
window_nth_part (PeWindow *win, int n)
{
  int k = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_PART || row->logical)
        continue;
      if (k == n)
        return row;
      k++;
    }

  return NULL;
}

static guint
window_n_parts (PeWindow *win)
{
  guint n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && !row->logical)
        n++;
    }

  return n;
}

/* --- MBR: partición extendida y particiones lógicas --------------------- */

static PartRow *
window_extended (PeWindow *win)
{
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->extended)
        return row;
    }

  return NULL;
}

static guint
window_n_logicals (PeWindow *win)
{
  guint n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->logical)
        n++;
    }

  return n;
}

static gint64
ext_used_mib (PeWindow *win)
{
  gint64 used = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->logical)
        used += row->gap_mib + row->size_mib;
    }

  return used;
}

/* Espacio libre al FINAL de la partición extendida (0 si no hay). Los huecos
 * entre lógicas no cuentan: son de la lógica que tienen detrás (gap_mib). */
static gint64
ext_free_mib (PeWindow *win)
{
  PartRow *ext = window_extended (win);

  return ext != NULL ? ext->size_mib - ext_used_mib (win) : 0;
}

/* Posición (MiB) donde empieza una partición lógica dentro de la extendida. */
static gint64
logical_offset_mib (PeWindow *win, PartRow *target)
{
  gint64 start = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == target)
        return start + other->gap_mib;
      if (other->logical)
        start += other->gap_mib + other->size_mib;
    }

  return start;
}

/* Siguiente partición lógica tras `row` dentro de la extendida, o NULL. */
static PartRow *
window_next_logical (PeWindow *win, PartRow *row)
{
  gboolean found = FALSE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == row)
        found = TRUE;
      else if (found && other->logical)
        return other;
    }

  return NULL;
}

/* La lógica que tiene delante el hueco libre más grande, o NULL si no hay
 * ningún hueco entre lógicas. */
static PartRow *
window_largest_logical_gap (PeWindow *win)
{
  PartRow *best = NULL;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->logical && other->gap_mib > 0 &&
          (best == NULL || other->gap_mib > best->gap_mib))
        best = other;
    }

  return best;
}

/* TRUE si dentro de la extendida cabe otra lógica: al final o en un hueco. */
static gboolean
ext_has_room (PeWindow *win)
{
  return ext_free_mib (win) > 0 || window_largest_logical_gap (win) != NULL;
}

/* Número de partición como en Linux: primarias 1-4, lógicas desde la 5. */
static int row_part_number (PartRow *row);

/* Número de partición a mostrar/exportar, tal como quedará en el disco:
 *   - una primaria (o la extendida) que se conserva mantiene su número;
 *   - las demás primarias reciben, en orden de disco, los números más bajos
 *     que no usa ninguna partición conservada (así los asigna parted);
 *   - las lógicas MBR se numeran desde 5 según su puesto en la cadena de
 *     lógicas del disco: primero las que se conservan, en su orden original
 *     (al borrar una lógica las que iban detrás bajan un número), y después
 *     las nuevas, en el orden en que se crean, que es el orden del disco.
 *     Comprobado con parted: una lógica nueva se añade al final de la cadena
 *     aunque quede situada delante de otra que ya existía. */
static int
row_device_number (PartRow *row)
{
  PeWindow *win = row->win;
  int candidate = 0;

  if (row->logical)
    {
      gboolean preserved = row_preserved (row);
      int before = 0;

      for (guint i = 0; i < win->rows->len; i++)
        {
          PartRow *other = g_ptr_array_index (win->rows, i);

          if (!other->logical || other == row)
            {
              if (other == row && !preserved)
                {
                  /* Una nueva va detrás de TODAS las conservadas: seguir
                   * contando solo las conservadas que queden */
                  for (guint j = i + 1; j < win->rows->len; j++)
                    {
                      PartRow *later = g_ptr_array_index (win->rows, j);

                      if (later->logical && row_preserved (later))
                        before++;
                    }
                  break;
                }
              continue;
            }

          if (row_preserved (other))
            {
              if (!preserved || other->orig_number < row->orig_number)
                before++;
            }
          else if (!preserved)
            before++;   /* otra lógica nueva creada antes que esta */
        }

      return MBR_MAX_PARTS + 1 + before;
    }

  if (row_preserved (row))
    return row->orig_number;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);
      gboolean taken;

      if (other->kind != ROW_PART || other->logical || row_preserved (other))
        continue;

      /* Siguiente número libre */
      do
        {
          candidate++;
          taken = FALSE;
          for (guint j = 0; j < win->rows->len && !taken; j++)
            {
              PartRow *kept = g_ptr_array_index (win->rows, j);

              taken = !kept->logical && row_preserved (kept) &&
                      kept->orig_number == candidate;
            }
        }
      while (taken);

      if (other == row)
        return candidate;
    }

  return row_part_number (row);
}

static int
row_part_number (PartRow *row)
{
  PeWindow *win = row->win;
  int n = 0;

  if (!row->logical)
    return window_part_index (win, row) + 1;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->logical)
        {
          n++;
          if (other == row)
            break;
        }
    }

  return MBR_MAX_PARTS + n;
}

/* Deja una partición lógica justo después de la extendida y de las demás
 * lógicas (el orden del arreglo es el orden del disco). */
static void
window_place_logical (PeWindow *win, PartRow *row)
{
  guint from, pos = 0;

  if (!g_ptr_array_find (win->rows, row, &from))
    return;

  g_ptr_array_steal_index (win->rows, from);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->extended || other->logical)
        pos = i + 1;
    }

  g_ptr_array_insert (win->rows, (gint) pos, row);
}

/* Espacio sin asignar del disco (los volúmenes lógicos no cuentan). */
static gint64
window_free_mib (PeWindow *win)
{
  gint64 used = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && !row->logical)
        used += row->size_mib + row->gap_mib;
    }

  return TOTAL_MIB - used;
}

/* Todo el espacio sin particionar: los huecos más el del final. */
static gint64
window_total_free_mib (PeWindow *win)
{
  gint64 used = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && !row->logical)
        used += row->size_mib;
    }

  return TOTAL_MIB - used;
}

/* Siguiente partición del disco tras `row` (ni lógicas ni LVM), o NULL. */
static PartRow *
window_next_part (PeWindow *win, PartRow *row)
{
  gboolean found = FALSE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->kind != ROW_PART || other->logical)
        continue;
      if (found)
        return other;
      if (other == row)
        found = TRUE;
    }

  return NULL;
}

/* Partición del segmento `index` de la barra (NULL si es espacio libre). */
static PartRow *
window_seg_part (PeWindow *win, int index)
{
  if (win->seg_rows == NULL || index < 0 || (guint) index >= win->seg_rows->len)
    return NULL;

  return g_ptr_array_index (win->seg_rows, index);
}

/* Segmento de la barra que ocupa la partición `row` (-1 si no está). */
static int
window_part_seg (PeWindow *win, PartRow *row)
{
  if (win->seg_rows == NULL || row == NULL)
    return -1;

  for (guint i = 0; i < win->seg_rows->len; i++)
    if (g_ptr_array_index (win->seg_rows, i) == row)
      return (int) i;

  return -1;
}

static guint
vg_n_pvs (PeWindow *win, guint vg_id)
{
  guint n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id == vg_id)
        n++;
    }

  return n;
}

static guint
vg_n_lvs (PeWindow *win, guint vg_id)
{
  guint n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_LV && row->vg_id == vg_id)
        n++;
    }

  return n;
}

static guint
window_n_free_pvs (PeWindow *win)
{
  return vg_n_pvs (win, 0);
}

static gint64
vg_capacity_mib (PeWindow *win, guint vg_id)
{
  gint64 cap = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id == vg_id)
        cap += row->size_mib;
    }

  return cap;
}

static gint64
vg_used_mib (PeWindow *win, guint vg_id)
{
  gint64 used = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_LV && row->vg_id == vg_id)
        used += row->size_mib;
    }

  return used;
}

static gint64
vg_free_mib (PeWindow *win, guint vg_id)
{
  return vg_capacity_mib (win, vg_id) - vg_used_mib (win, vg_id);
}

/* TRUE si detrás de `row`, entre las de su misma clase (lógicas con lógicas,
 * primarias y extendida entre sí), hay alguna partición del disco que se
 * conserva en su sitio. */
static gboolean
row_preserved_after (PartRow *row)
{
  PeWindow *win = row->win;
  gboolean found = FALSE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == row)
        found = TRUE;
      else if (found && other->kind == ROW_PART &&
               other->logical == row->logical && row_preserved (other))
        return TRUE;
    }

  return FALSE;
}

/* Límites de tamaño de una fila:
 *  - partición: crece sobre el hueco que tenga detrás y, si detrás no hay
 *    ninguna partición que se conserve, también sobre el espacio libre del
 *    final (las siguientes se desplazan). Si detrás hay una partición que
 *    se conserva, solo crece hasta tocarla: empujarla le haría perder sus
 *    datos sin que el usuario lo haya pedido.
 *    Si es un volumen físico en uso, no puede quedar por debajo de lo que
 *    ocupan sus volúmenes lógicos.
 *  - volumen lógico: crece con el espacio libre de su grupo. */
static gint64
row_max_mib (PartRow *row)
{
  PartRow *next;
  gint64 max;

  if (row->kind == ROW_LV)
    return row->size_mib + vg_free_mib (row->win, row->vg_id);

  if (row->kind != ROW_PART)
    return row->size_mib + window_free_mib (row->win);

  next = row->logical ? window_next_logical (row->win, row)
                      : window_next_part (row->win, row);
  max = row->size_mib + (next != NULL ? next->gap_mib : 0);

  if (!row_preserved_after (row))
    max += row->logical ? ext_free_mib (row->win) : window_free_mib (row->win);

  return max;
}

static gint64
row_min_mib (PartRow *row)
{
  /* La extendida no puede quedar más pequeña que sus lógicas. */
  if (row->extended)
    return MAX ((gint64) 1, ext_used_mib (row->win));

  if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id != 0)
    {
      /* Los volúmenes lógicos se reducen en proporción: basta con que
       * quede al menos 1 MiB por cada volumen lógico del grupo. */
      gint64 spare = vg_capacity_mib (row->win, row->vg_id) -
                     (gint64) vg_n_lvs (row->win, row->vg_id);

      return MAX ((gint64) 1, row->size_mib - MAX ((gint64) 0, spare));
    }

  return 1;
}

/* Cambia el tamaño de un grupo de volúmenes (porque creció o se encogió un
 * volumen físico) y reparte el cambio entre sus volúmenes lógicos en la
 * misma proporción. Si el grupo estaba totalmente asignado, lo sigue
 * estando: el último volumen absorbe lo que sobre del redondeo. */
static void
vg_rescale_lvs (PeWindow *win, guint vg_id, gint64 old_cap, gint64 new_cap)
{
  GPtrArray *lvs;
  gint64 used_before, total = 0;
  PartRow *last = NULL;

  if (vg_id == 0 || old_cap <= 0 || new_cap <= 0 || old_cap == new_cap)
    return;

  used_before = vg_used_mib (win, vg_id);
  lvs = g_ptr_array_new ();

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_LV && row->vg_id == vg_id)
        g_ptr_array_add (lvs, row);
    }

  if (lvs->len == 0)
    {
      g_ptr_array_free (lvs, TRUE);
      return;
    }

  for (guint i = 0; i < lvs->len; i++)
    {
      PartRow *lv = g_ptr_array_index (lvs, i);
      gint64 size = (gint64) ((double) lv->size_mib * (double) new_cap /
                              (double) old_cap);

      lv->size_mib = MAX ((gint64) 1, size);
      total += lv->size_mib;
      last = lv;
    }

  if (used_before >= old_cap && total < new_cap)
    {
      last->size_mib += new_cap - total;
      total = new_cap;
    }

  /* El mínimo de 1 MiB por volumen puede pasarse: recorta el más grande. */
  while (total > new_cap)
    {
      PartRow *big = NULL;
      gint64 cut;

      for (guint i = 0; i < lvs->len; i++)
        {
          PartRow *lv = g_ptr_array_index (lvs, i);

          if (lv->size_mib > 1 && (big == NULL || lv->size_mib > big->size_mib))
            big = lv;
        }

      if (big == NULL)
        break;

      cut = MIN (total - new_cap, big->size_mib - 1);
      big->size_mib -= cut;
      total -= cut;
    }

  for (guint i = 0; i < lvs->len; i++)
    {
      PartRow *lv = g_ptr_array_index (lvs, i);

      lv->unit = lv->size_mib >= 1024 ? 1 : 0;
    }

  g_ptr_array_free (lvs, TRUE);
}

/* Único punto por donde cambia el tamaño de una partición/volumen: si es un
 * volumen físico de un grupo, sus volúmenes lógicos se ajustan solos. */
static void
row_set_size (PartRow *row, gint64 mib)
{
  PeWindow *win = row->win;
  gboolean in_vg = row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id != 0;
  gint64 old_cap = in_vg ? vg_capacity_mib (win, row->vg_id) : 0;

  /* Cambiar el tamaño mueve el borde DERECHO: las particiones siguientes
   * no se desplazan. Al crecer se ocupa primero el hueco de detrás; al
   * encoger, el espacio liberado queda como hueco antes de la siguiente. */
  if (row->kind == ROW_PART)
    {
      PartRow *next = row->logical ? window_next_logical (win, row)
                                   : window_next_part (win, row);
      gint64 delta = mib - row->size_mib;

      if (next != NULL)
        {
          if (delta > 0)
            next->gap_mib -= MIN (delta, next->gap_mib);
          else
            next->gap_mib += -delta;
        }
    }

  row->size_mib = mib;

  if (in_vg)
    vg_rescale_lvs (win, row->vg_id, old_cap, vg_capacity_mib (win, row->vg_id));
}

static guint
row_selected_vg_id (PartRow *sel)
{
  if (sel == NULL)
    return 0;

  return sel->vg_id; /* VG: su id; LV: su grupo; PV: su grupo o 0 */
}

/* HSL -> RGB sin libm (h en grados, s y l en 0..1). */
static GdkRGBA
color_from_hsl (double h, double s, double l)
{
  double c, x, m, hp, r = 0.0, g = 0.0, b = 0.0, t;
  GdkRGBA out;

  h = h - 360.0 * (double) (int) (h / 360.0);
  hp = h / 60.0;
  c = (1.0 - ABS (2.0 * l - 1.0)) * s;
  t = hp - 2.0 * (double) (int) (hp / 2.0);
  x = c * (1.0 - ABS (t - 1.0));
  m = l - c / 2.0;

  if (hp < 1.0)      { r = c; g = x; }
  else if (hp < 2.0) { r = x; g = c; }
  else if (hp < 3.0) { g = c; b = x; }
  else if (hp < 4.0) { g = x; b = c; }
  else if (hp < 5.0) { r = x; b = c; }
  else               { r = c; b = x; }

  out.red   = r + m;
  out.green = g + m;
  out.blue  = b + m;
  out.alpha = 1.0;

  return out;
}

/* ¿Dos colores se confunden a simple vista? (distancia RGB < ~0.11) */
static gboolean
color_is_near (const GdkRGBA *a, const GdkRGBA *b)
{
  double dr = a->red - b->red;
  double dg = a->green - b->green;
  double db = a->blue - b->blue;

  return dr * dr + dg * dg + db * db < 0.012;
}

static gboolean
window_color_in_use (PeWindow *win, const GdkRGBA *candidate)
{
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_VG && color_is_near (&row->color, candidate))
        return TRUE;
    }

  return FALSE;
}

/* Primer color libre: primero la paleta (empezando en `start`); cuando se
 * agota, se generan tonos nuevos (ángulo áureo) distintos de todos los
 * que ya se usan, así que nunca se repite el mismo azul. */
static GdkRGBA
window_pick_color_from (PeWindow *win, guint start)
{
  guint n = G_N_ELEMENTS (PALETTE);

  for (guint c = 0; c < n; c++)
    {
      const GdkRGBA *candidate = &PALETTE[(start + c) % n];

      if (!window_color_in_use (win, candidate))
        return *candidate;
    }

  for (guint k = 0; k < 720; k++)
    {
      double hue = 25.0 + (double) k * 137.508;
      double light = 0.58 + 0.08 * (double) (k % 3);
      double sat = 0.55 + 0.10 * (double) ((k / 3) % 3);
      GdkRGBA candidate = color_from_hsl (hue, sat, light);

      if (!window_color_in_use (win, &candidate))
        return candidate;
    }

  return PALETTE[start % n];
}

static GdkRGBA
window_pick_color (PeWindow *win)
{
  return window_pick_color_from (win, 0);
}

/* Color para un volumen lógico nuevo (LVM): desde el celeste. */
static GdkRGBA
window_pick_lv_color (PeWindow *win)
{
  return window_pick_color_from (win, 4);
}

static EncState
row_enc_state (PartRow *row)
{
  if (!row->encrypted)
    return ENC_OFF;

  if (row->password[0] != '\0' && strcmp (row->password, row->confirm) == 0)
    return ENC_OK;

  return ENC_BAD;
}

/* Nombre del volumen lógico: su etiqueta o lvN. */
static char *
lv_name (PartRow *row)
{
  PeWindow *win = row->win;
  guint n = 0;

  if (row->label != NULL && row->label[0] != '\0')
    return g_strdup (row->label);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->kind == ROW_LV && other->vg_id == row->vg_id)
        {
          n++;
          if (other == row)
            break;
        }
    }

  return g_strdup_printf ("lv%u", n);
}

/* Nombre que se muestra en la barra/leyenda: la etiqueta si existe,
 * si no, un nombre razonable según el punto de montaje. */
static char *
row_display_name (PartRow *row, guint index)
{
  const char *mount = MOUNT_NAMES[row->mount];

  if (row->extended)
    return g_strdup (T ("Extendida"));

  if (row->label != NULL && row->label[0] != '\0')
    return g_strdup (row->label);
  if (row->fs == FS_LVM)
    {
      PartRow *vg = window_find_vg (row->win, row->vg_id);

      if (vg != NULL)
        return g_strdup_printf ("LVM · %s", vg->vg_name);
      return g_strdup (T ("Volumen físico LVM"));
    }
  if (row->fs == FS_SWAP)
    return g_strdup ("SWAP");
  if (row->mount == MOUNT_EFI)
    return g_strdup (T ("Sistema EFI"));
  if (strcmp (mount, "/") == 0)
    return g_strdup (T ("Raíz"));
  if (strcmp (mount, "/home") == 0)
    return g_strdup (T ("Datos de usuario"));
  if (row->mount != MOUNT_NONE)
    return g_strdup (mount);

  return g_strdup_printf (T ("Partición %u"), index + 1);
}

static char *
row_name_text (PartRow *row)
{
  if (row->kind == ROW_LV)
    {
      PartRow *vg = window_find_vg (row->win, row->vg_id);
      g_autofree char *lv = lv_name (row);

      return g_strdup_printf ("↳ %s-%s", vg != NULL ? vg->vg_name : "vg", lv);
    }

  {
    g_autofree char *device = part_device_name (row->win, row_device_number (row));

    if (row->logical)
      return g_strdup_printf ("↳ %s", device);

    return g_steal_pointer (&device);
  }
}

/* --------------------------------------------------------------------- *
 * Reglas de compatibilidad (sistema de archivos / montaje / cifrado)
 * --------------------------------------------------------------------- */

/* Deja la fila en un estado coherente tras un cambio. Devuelve un mensaje
 * explicando lo que se corrigió, o NULL si no hizo falta nada. */
static const char *
row_enforce_rules (PartRow *row)
{
  const char *msg = NULL;

  /* Las lógicas viven dentro del bloque de la extendida, donde la barra no
   * puede dibujar además los volúmenes lógicos de LVM: solo en primarias. */
  if (row->logical && row->fs == FS_LVM)
    {
      row->fs = FS_EXT4;
      msg = T ("LVM PV solo se admite en particiones primarias.");
    }

  /* SWAP y volúmenes físicos LVM no se montan ni llevan etiqueta de montaje. */
  if ((row->fs == FS_SWAP || row->fs == FS_LVM) && row->mount != MOUNT_NONE)
    {
      row->mount = MOUNT_NONE;
      msg = T ("SWAP y LVM PV no se montan en un directorio.");
    }

  if (row->fs == FS_LVM && row->label[0] != '\0')
    {
      g_free (row->label);
      row->label = g_strdup ("");
    }

  /* FAT32/NTFS: solo sin montar (o FAT32 en /boot/efi). */
  if ((row->fs == FS_FAT32 || row->fs == FS_NTFS) &&
      row->mount != MOUNT_NONE &&
      !(row->fs == FS_FAT32 && row->mount == MOUNT_EFI))
    {
      row->mount = MOUNT_NONE;
      msg = T ("FAT32 y NTFS no pueden usarse como sistema de Linux; "
            "solo FAT32 en /boot/efi.");
    }

  /* /boot/efi exige FAT32. */
  if (row->mount == MOUNT_EFI && row->fs != FS_FAT32)
    {
      row->mount = MOUNT_NONE;
      msg = T ("/boot/efi requiere FAT32.");
    }

  /* /boot y /boot/efi se leen antes de pedir la clave: sin cifrado. */
  if ((row->mount == MOUNT_BOOT || row->mount == MOUNT_EFI) && row->encrypted)
    {
      row->encrypted = FALSE;
      row_set_secret (&row->password, "");
      row_set_secret (&row->confirm, "");
      msg = T ("/boot y /boot/efi no se pueden cifrar; se desactivó el cifrado.");
    }

  return msg;
}

/* Posición (1, 2, ...) de un volumen lógico entre los de su grupo. */
static guint
row_lv_order (PartRow *row)
{
  PeWindow *win = row->win;
  guint n = 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other->kind == ROW_LV && other->vg_id == row->vg_id)
        {
          n++;
          if (other == row)
            break;
        }
    }

  return n;
}

/* Primer volumen físico (en orden de disco) de un grupo. */
static PartRow *
window_first_pv (PeWindow *win, guint vg_id)
{
  if (vg_id == 0)
    return NULL;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id == vg_id)
        return row;
    }

  return NULL;
}

/* Orden de la lista: cada partición en el orden del disco y, justo debajo
 * de su primer volumen físico, el grupo de volúmenes con sus volúmenes
 * lógicos. Devuelve TRUE si alguna clave cambió (hay que reordenar). */
static gboolean
window_update_sort_keys (PeWindow *win)
{
  const gint64 UNANCHORED = G_GINT64_CONSTANT (1000000000000);
  gint64 k = 0, ext_k = 0;
  guint lg = 0;
  gboolean changed = FALSE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG)
        row->new_key = UNANCHORED + (gint64) row->vg_id * 1000000;
      else if (row->kind == ROW_LV)
        row->new_key = UNANCHORED + (gint64) row->vg_id * 1000000 +
                       2000 + row_lv_order (row);
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      PartRow *vg;

      if (row->kind != ROW_PART)
        continue;

      if (row->logical)
        {
          /* justo debajo de su extendida */
          lg++;
          row->new_key = ext_k * 1000000 + 100 + lg;
          continue;
        }

      k++;
      row->new_key = k * 1000000;
      if (row->extended)
        ext_k = k;

      if (row->fs != FS_LVM || row->vg_id == 0)
        continue;

      vg = window_find_vg (win, row->vg_id);
      if (vg == NULL || vg->new_key < UNANCHORED || window_first_pv (win, vg->vg_id) != row)
        continue;

      vg->new_key = k * 1000000 + 1000;
      for (guint j = 0; j < win->rows->len; j++)
        {
          PartRow *lv = g_ptr_array_index (win->rows, j);

          if (lv->kind == ROW_LV && lv->vg_id == vg->vg_id)
            lv->new_key = k * 1000000 + 2000 + row_lv_order (lv);
        }
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->sort_key != row->new_key)
        {
          row->sort_key = row->new_key;
          changed = TRUE;
        }
    }

  return changed;
}

/* Subdivisiones de un volumen físico: la parte del espacio del grupo que
 * le toca (los PV se ponen uno tras otro) ocupada por los volúmenes lógicos.
 * Devuelve el número de subdivisiones y rellena los arreglos (g_free). */
static guint
row_build_subs (PartRow *pv, double **fractions, GdkRGBA **colors,
                guint **ids, gboolean **resizable)
{
  PeWindow *win = pv->win;
  gint64 start = 0, end, cursor = 0;
  guint n = 0, max = vg_n_lvs (win, pv->vg_id);

  *fractions = NULL;
  *colors = NULL;
  *ids = NULL;
  *resizable = NULL;

  if (pv->fs != FS_LVM || pv->vg_id == 0 || max == 0)
    return 0;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == pv)
        break;
      if (other->kind == ROW_PART && other->fs == FS_LVM && other->vg_id == pv->vg_id)
        start += other->size_mib;
    }
  end = start + pv->size_mib;

  *fractions = g_new0 (double, max);
  *colors = g_new0 (GdkRGBA, max);
  *ids = g_new0 (guint, max);
  *resizable = g_new0 (gboolean, max);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *lv = g_ptr_array_index (win->rows, i);
      gint64 l0, l1, a, b;

      if (lv->kind != ROW_LV || lv->vg_id != pv->vg_id)
        continue;

      l0 = cursor;
      l1 = cursor + lv->size_mib;
      cursor = l1;

      a = MAX (l0, start);
      b = MIN (l1, end);
      if (b <= a)
        continue;

      (*fractions)[n] = (double) (b - a) / (double) pv->size_mib;
      (*colors)[n] = lv->color;
      (*ids)[n] = lv->id;
      /* el borde derecho solo se arrastra si el LV termina en este PV */
      (*resizable)[n] = l1 > start && l1 <= end;
      n++;
    }

  if (n == 0)
    {
      g_clear_pointer (fractions, g_free);
      g_clear_pointer (colors, g_free);
      g_clear_pointer (ids, g_free);
      g_clear_pointer (resizable, g_free);
    }

  return n;
}

/* Subdivisiones de la partición extendida: sus particiones lógicas, una tras
 * otra desde la izquierda; lo que sobra es espacio libre dentro de la extendida. */
static guint
row_build_ext_subs (PartRow *ext, double **fractions, GdkRGBA **colors,
                    guint **ids, gboolean **resizable)
{
  PeWindow *win = ext->win;
  guint n = 0, max = 2 * window_n_logicals (win);

  *fractions = NULL;
  *colors = NULL;
  *ids = NULL;
  *resizable = NULL;

  if (!ext->extended || max == 0 || ext->size_mib <= 0)
    return 0;

  *fractions = g_new0 (double, max);
  *colors = g_new0 (GdkRGBA, max);
  *ids = g_new0 (guint, max);
  *resizable = g_new0 (gboolean, max);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *lg = g_ptr_array_index (win->rows, i);

      if (!lg->logical)
        continue;

      /* Hueco libre delante de esta lógica: bloque transparente (id 0), se
       * ve el fondo de la extendida igual que el espacio libre del final. */
      if (lg->gap_mib > 0)
        {
          (*fractions)[n] = (double) lg->gap_mib / (double) ext->size_mib;
          (*colors)[n] = (GdkRGBA) { 0, 0, 0, 0 };
          (*ids)[n] = 0;
          (*resizable)[n] = FALSE;
          n++;
        }

      (*fractions)[n] = (double) lg->size_mib / (double) ext->size_mib;
      (*colors)[n] = lg->color;
      (*ids)[n] = lg->id;
      (*resizable)[n] = TRUE;
      n++;
    }

  return n;
}

/* --------------------------------------------------------------------- *
 * Leyenda
 * --------------------------------------------------------------------- */

static void
legend_swatch_draw (GtkDrawingArea *area,
                    cairo_t        *cr,
                    int             width,
                    int             height,
                    gpointer        user_data)
{
  const GdkRGBA *color = user_data;
  double radius = MIN (width, height) / 2.0;

  cairo_arc (cr, width / 2.0, height / 2.0, radius, 0, 2 * G_PI);
  gdk_cairo_set_source_rgba (cr, color);
  cairo_fill (cr);
}

static GtkWidget *
create_legend_item (const char *name, const char *size_text, const GdkRGBA *color)
{
  GtkWidget *box, *swatch, *labels, *name_label, *size_label;
  GdkRGBA *color_copy;

  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);

  swatch = gtk_drawing_area_new ();
  gtk_drawing_area_set_content_width (GTK_DRAWING_AREA (swatch), 14);
  gtk_drawing_area_set_content_height (GTK_DRAWING_AREA (swatch), 14);
  gtk_widget_set_valign (swatch, GTK_ALIGN_CENTER);

  color_copy = g_new (GdkRGBA, 1);
  *color_copy = *color;
  gtk_drawing_area_set_draw_func (GTK_DRAWING_AREA (swatch),
                                  legend_swatch_draw, color_copy, g_free);
  gtk_box_append (GTK_BOX (box), swatch);

  labels = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);

  name_label = gtk_label_new (name);
  gtk_widget_add_css_class (name_label, "heading");
  gtk_label_set_xalign (GTK_LABEL (name_label), 0.0);

  size_label = gtk_label_new (size_text);
  gtk_widget_add_css_class (size_label, "dim-label");
  gtk_label_set_xalign (GTK_LABEL (size_label), 0.0);

  gtk_box_append (GTK_BOX (labels), name_label);
  gtk_box_append (GTK_BOX (labels), size_label);
  gtk_box_append (GTK_BOX (box), labels);

  return box;
}

static void
window_rebuild_legend (PeWindow *win)
{
  GtkWidget *child;
  gint64 free_mib = window_total_free_mib (win);
  guint index = 0;

  while ((child = gtk_widget_get_first_child (GTK_WIDGET (win->legend_box))) != NULL)
    gtk_flow_box_remove (win->legend_box, child);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      g_autofree char *name = NULL;
      g_autofree char *size = NULL;

      if (row->kind != ROW_PART)
        continue;

      name = row_display_name (row, index++);
      size = format_size (row->size_mib);

      if (row_enc_state (row) == ENC_OK)
        {
          char *tmp = g_strdup_printf ("%s · LUKS", size);

          g_free (size);
          size = tmp;
        }

      gtk_flow_box_append (win->legend_box,
                           create_legend_item (name, size, &row->color));
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      PartRow *vg;
      g_autofree char *lv = NULL;
      g_autofree char *name = NULL;
      g_autofree char *size = NULL;
      g_autofree char *text = NULL;

      if (row->kind != ROW_LV)
        continue;

      vg = window_find_vg (win, row->vg_id);
      lv = lv_name (row);
      name = g_strdup_printf ("%s-%s", vg != NULL ? vg->vg_name : "vg", lv);
      size = format_size (row->size_mib);
      text = g_strdup_printf ("LV · %s", size);

      gtk_flow_box_append (win->legend_box,
                           create_legend_item (name, text, &row->color));
    }

  if (free_mib > 0)
    {
      g_autofree char *size = format_size (free_mib);

      gtk_flow_box_append (win->legend_box,
                           create_legend_item (T ("Espacio libre"), size, &FREE_COLOR));
    }
}

/* --------------------------------------------------------------------- *
 * Barra
 * --------------------------------------------------------------------- */

/* Segmento de espacio libre de `mib` MiB, con el tamaño como texto. */
static void
segment_set_free (PartitionSegment *seg, PeWindow *win, gint64 mib)
{
  g_autofree char *size = format_size (mib);

  seg->name       = g_strdup_printf (T ("%s libres"), size);
  seg->fraction   = (double) mib / (double) TOTAL_MIB;
  seg->color      = FREE_COLOR;
  seg->free_space = TRUE;
}

/* Texto que se dibuja dentro de un bloque interno de la barra: nombre y
 * tamaño en dos líneas, como en los segmentos de las particiones.
 *   volumen lógico LVM:  "vg0-home\n135,95 GiB"
 *   partición lógica:    "/dev/sda5\n20,00 GiB" */
static char *
sub_block_text (PartRow *row)
{
  PeWindow *win = row->win;
  g_autofree char *size = format_size (row->size_mib);

  if (row->kind == ROW_LV)
    {
      PartRow *vg = window_find_vg (win, row->vg_id);
      g_autofree char *lv = lv_name (row);

      return g_strdup_printf ("%s-%s\n%s", vg != NULL ? vg->vg_name : "vg", lv, size);
    }

  {
    g_autofree char *device = part_device_name (win, row_device_number (row));
    g_autofree char *dir = g_path_get_dirname (win->disk_path);

    return g_strdup_printf ("%s/%s\n%s", dir, device, size);
  }
}

static void
window_rebuild_bar (PeWindow *win)
{
  gint64 free_mib = window_free_mib (win);
  guint n = window_n_parts (win);
  guint total = 0;
  PartitionSegment *segs;
  PartRow *sel;

  if (win->seg_rows == NULL)
    {
      win->seg_rows = g_ptr_array_new ();
      win->seg_gap_owner = g_ptr_array_new ();
    }
  g_ptr_array_set_size (win->seg_rows, 0);
  g_ptr_array_set_size (win->seg_gap_owner, 0);

  /* Como mucho: un hueco + una partición por cada una, más el libre final */
  segs = g_new0 (PartitionSegment, 2 * n + 1);

  for (guint i = 0; i < n; i++)
    {
      PartRow *row = window_nth_part (win, (int) i);

      if (row->gap_mib > 0)
        {
          segment_set_free (&segs[total], win, row->gap_mib);
          g_ptr_array_add (win->seg_rows, NULL);
          g_ptr_array_add (win->seg_gap_owner, row);
          total++;
        }

      {
        /* Dentro del segmento: nombre del dispositivo y tamaño */
        g_autofree char *device = part_device_name (win, row_device_number (row));
        g_autofree char *dir = g_path_get_dirname (win->disk_path);
        g_autofree char *size = format_size (row->size_mib);

        /* Ruta completa, como en GParted: "/dev/sda3" */
        segs[total].name = g_strdup_printf ("%s/%s\n%s", dir, device, size);
      }
      segs[total].fraction   = (double) row->size_mib / (double) TOTAL_MIB;
      segs[total].color      = row->color;
      segs[total].free_space = FALSE;
      segs[total].n_subs     = row->extended
        ? row_build_ext_subs (row, &segs[total].sub_fractions,
                              &segs[total].sub_colors,
                              &segs[total].sub_ids,
                              &segs[total].sub_resizable)
        : row_build_subs (row, &segs[total].sub_fractions,
                          &segs[total].sub_colors,
                          &segs[total].sub_ids,
                          &segs[total].sub_resizable);

      /* Texto de cada bloque interno ("" en los huecos, que no llevan) */
      if (segs[total].n_subs > 0)
        {
          segs[total].sub_names = g_new0 (char *, segs[total].n_subs + 1);

          for (guint j = 0; j < segs[total].n_subs; j++)
            {
              PartRow *sub = segs[total].sub_ids[j] != 0
                               ? window_find_by_id (win, segs[total].sub_ids[j]) : NULL;

              segs[total].sub_names[j] = sub != NULL ? sub_block_text (sub) : g_strdup ("");
            }
        }

      g_ptr_array_add (win->seg_rows, row);
      g_ptr_array_add (win->seg_gap_owner, NULL);
      total++;
    }

  if (free_mib > 0)
    {
      segment_set_free (&segs[total], win, free_mib);
      g_ptr_array_add (win->seg_rows, NULL);
      g_ptr_array_add (win->seg_gap_owner, NULL);
      total++;
    }

  partition_bar_set_segments (win->partition_bar, total > 0 ? segs : NULL, total);

  /* Los huecos cambian la posición de los segmentos: volver a marcar el
   * de la fila seleccionada. */
  sel = window_selected_row (win);
  if (sel != NULL && (sel->kind == ROW_LV || sel->logical))
    partition_bar_set_selected_sub (win->partition_bar, sel->id);
  else
    partition_bar_set_selected (win->partition_bar,
                                (sel != NULL && sel->kind == ROW_PART)
                                  ? window_part_seg (win, sel) : -1);

  for (guint i = 0; i < total; i++)
    {
      g_free (segs[i].name);
      g_free (segs[i].sub_fractions);
      g_free (segs[i].sub_colors);
      g_free (segs[i].sub_ids);
      g_free (segs[i].sub_resizable);
      g_strfreev (segs[i].sub_names);
    }
  g_free (segs);
}

/* --------------------------------------------------------------------- *
 * Sincronización de una fila con su modelo
 * --------------------------------------------------------------------- */

static const char *
enc_state_text (EncState state)
{
  switch (state)
    {
    case ENC_OK:  return T ("Cifrado");
    case ENC_BAD: return T ("Clave inválida");
    default:      return "No";
    }
}

static void
row_update_view (PartRow *row)
{
  g_autofree char *size = format_size (row->size_mib);
  g_autofree char *name = row_name_text (row);
  g_autofree char *fs_text = NULL;

  if (row->fs == FS_LVM && row->vg_id != 0)
    {
      PartRow *vg = window_find_vg (row->win, row->vg_id);

      fs_text = g_strdup_printf ("LVM PV · %s", vg != NULL ? vg->vg_name : "?");
    }
  else if (row->extended)
    fs_text = g_strdup (T ("Extendida"));
  else if (row->kind == ROW_PART && row->existing && !row_will_format (row))
    {
      /* Partición del disco que se conserva tal cual */
      const char *real = row->orig_fs_known ? FS_NAMES[row->fs]
                       : (row->orig_fs_name != NULL && row->orig_fs_name[0] != '\0')
                           ? row->orig_fs_name : T ("sin formato");

      fs_text = g_strdup_printf (T ("%s · se conserva"), real);
    }
  else if (row->kind == ROW_PART && row->existing)
    fs_text = g_strdup_printf (T ("%s · se formatea"), FS_NAMES[row->fs]);
  else
    fs_text = g_strdup (FS_NAMES[row->fs]);

  gtk_label_set_text (GTK_LABEL (row->name_label), name);
  gtk_label_set_text (GTK_LABEL (row->fs_view), fs_text);
  gtk_label_set_text (GTK_LABEL (row->mount_view),
                      row->mount == MOUNT_NONE ? "" : MOUNT_NAMES[row->mount]);
  gtk_label_set_text (GTK_LABEL (row->size_view), size);
  gtk_label_set_text (GTK_LABEL (row->label_view), row->label ? row->label : "");
  gtk_label_set_text (GTK_LABEL (row->enc_view),
                      row->extended ? "" : enc_state_text (row_enc_state (row)));

  /* La extendida y las lógicas no se reordenan con el mouse. */
  if (row->kind == ROW_PART)
    gtk_widget_set_opacity (row->handle,
                            (row->extended || row->logical) ? 0.0 : 1.0);
}

static void
row_sync_encryption (PartRow *row)
{
  EncState state = row_enc_state (row);
  gboolean can_encrypt = row->mount != MOUNT_BOOT && row->mount != MOUNT_EFI;
  const char *status;
  const char *icon;

  gtk_switch_set_active (GTK_SWITCH (row->enc_switch), row->encrypted);

  if (g_strcmp0 (gtk_editable_get_text (GTK_EDITABLE (row->pw_entry)),
                 row->password) != 0)
    gtk_editable_set_text (GTK_EDITABLE (row->pw_entry), row->password);
  if (g_strcmp0 (gtk_editable_get_text (GTK_EDITABLE (row->confirm_entry)),
                 row->confirm) != 0)
    gtk_editable_set_text (GTK_EDITABLE (row->confirm_entry), row->confirm);

  gtk_widget_set_sensitive (row->pw_entry, row->encrypted);
  gtk_widget_set_sensitive (row->confirm_entry, row->encrypted);
  gtk_widget_set_sensitive (row->enc_button, can_encrypt);
  gtk_widget_set_tooltip_text (row->enc_button,
                               can_encrypt ? T ("Configurar cifrado (LUKS)")
                                           : T ("/boot y /boot/efi no se pueden cifrar"));

  if (state == ENC_OFF)
    {
      status = T ("Este volumen no estará cifrado.");
      icon = "changes-allow-symbolic";
    }
  else if (state == ENC_OK)
    {
      status = T ("Las contraseñas coinciden.");
      icon = "changes-prevent-symbolic";
    }
  else if (row->password[0] == '\0')
    {
      status = T ("Escribe una contraseña para continuar.");
      icon = "dialog-warning-symbolic";
    }
  else if (row->confirm[0] == '\0')
    {
      status = T ("Repite la contraseña para confirmarla.");
      icon = "dialog-warning-symbolic";
    }
  else
    {
      status = T ("Las contraseñas no coinciden: la clave no es válida.");
      icon = "dialog-warning-symbolic";
    }

  gtk_label_set_text (GTK_LABEL (row->enc_status), status);
  gtk_widget_remove_css_class (row->enc_status, "error");
  gtk_widget_remove_css_class (row->enc_status, "success");
  if (state == ENC_BAD)
    gtk_widget_add_css_class (row->enc_status, "error");
  else if (state == ENC_OK)
    gtk_widget_add_css_class (row->enc_status, "success");

  adw_button_content_set_icon_name (ADW_BUTTON_CONTENT (row->enc_content), icon);
  adw_button_content_set_label (ADW_BUTTON_CONTENT (row->enc_content),
                                enc_state_text (state));
  gtk_widget_remove_css_class (row->enc_button, "error");
  gtk_widget_remove_css_class (row->enc_button, "success");
  if (state == ENC_BAD)
    gtk_widget_add_css_class (row->enc_button, "error");
  else if (state == ENC_OK)
    gtk_widget_add_css_class (row->enc_button, "success");
}

static void
row_sync_controls (PartRow *row)
{
  gtk_drop_down_set_selected (GTK_DROP_DOWN (row->fs_drop), row->fs);
  gtk_drop_down_set_selected (GTK_DROP_DOWN (row->mount_drop), row->mount);
  gtk_widget_set_sensitive (row->mount_drop,
                            row->fs != FS_SWAP && row->fs != FS_LVM);
  gtk_widget_set_sensitive (row->entry, row->fs != FS_LVM);
  gtk_drop_down_set_selected (GTK_DROP_DOWN (row->unit_drop), row->unit);

  if (g_strcmp0 (gtk_editable_get_text (GTK_EDITABLE (row->entry)),
                 row->label ? row->label : "") != 0)
    gtk_editable_set_text (GTK_EDITABLE (row->entry), row->label ? row->label : "");

  /* "Formatear": solo para particiones del disco que siguen en su sitio
   * (las nuevas, movidas o reducidas se formatean siempre). */
  if (row->format_check != NULL)
    {
      gboolean can_keep = !row->extended && row_preserved (row);

      gtk_widget_set_visible (row->format_check, can_keep);
      gtk_check_button_set_active (GTK_CHECK_BUTTON (row->format_check),
                                   row_will_format (row));
    }

  row_sync_encryption (row);

  /* La extendida es solo un contenedor: sin sistema de archivos, montaje,
   * etiqueta ni cifrado. */
  gtk_widget_set_sensitive (row->fs_drop, !row->extended);
  if (row->extended)
    {
      gtk_widget_set_sensitive (row->mount_drop, FALSE);
      gtk_widget_set_sensitive (row->entry, FALSE);
      gtk_widget_set_sensitive (row->enc_button, FALSE);
      gtk_widget_set_tooltip_text (row->enc_button,
                                   T ("La partición extendida es solo un contenedor"));
    }
}

/* Ajusta los límites del SpinButton según row_min_mib() / row_max_mib(). */
static void
row_sync_spin (PartRow *row)
{
  PeWindow *win = row->win;
  gboolean gib = row->unit == 1;
  double factor = unit_factor (row->unit);
  gint64 min_mib = row_min_mib (row);
  gint64 max_mib = row_max_mib (row);
  double lower, upper = max_mib / factor;
  GtkAdjustment *adj = gtk_spin_button_get_adjustment (GTK_SPIN_BUTTON (row->spin));

  if (gib)
    lower = MAX (0.01, (double) ((min_mib * 100 + 1023) / 1024) / 100.0);
  else
    lower = (double) min_mib;

  if (lower > upper)
    lower = upper;

  win->updating++;
  gtk_adjustment_configure (adj,
                            row->size_mib / factor,
                            lower, upper,
                            gib ? 0.5 : 64.0,
                            gib ? 1.0 : 256.0,
                            0.0);
  gtk_spin_button_set_digits (GTK_SPIN_BUTTON (row->spin), gib ? 2 : 0);
  win->updating--;
}

static void
row_set_editing (PartRow *row, gboolean editing)
{
  const char *page = editing ? "edit" : "view";

  for (guint c = COL_FS; c < N_COLS; c++)
    gtk_stack_set_visible_child_name (GTK_STACK (row->stacks[c]), page);
}

/* --- fila de grupo de volúmenes --------------------------------------- */

static gboolean
vg_name_conflict (PeWindow *win, PartRow *vg)
{
  if (vg->vg_name[0] == '\0')
    return TRUE;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other != vg && other->kind == ROW_VG &&
          strcmp (other->vg_name, vg->vg_name) == 0)
        return TRUE;
    }

  return FALSE;
}

static void
vg_row_update (PartRow *vg)
{
  PeWindow *win = vg->win;
  gint64 cap  = vg_capacity_mib (win, vg->vg_id);
  gint64 used = vg_used_mib (win, vg->vg_id);
  guint n_pv  = vg_n_pvs (win, vg->vg_id);
  g_autofree char *pv_text = g_strdup_printf (T ("Volúmenes físicos (%u)"), n_pv);
  g_autofree char *info = NULL;

  if (g_strcmp0 (gtk_editable_get_text (GTK_EDITABLE (vg->vg_entry)), vg->vg_name) != 0)
    gtk_editable_set_text (GTK_EDITABLE (vg->vg_entry), vg->vg_name);

  if (vg_name_conflict (win, vg))
    gtk_widget_add_css_class (vg->vg_entry, "error");
  else
    gtk_widget_remove_css_class (vg->vg_entry, "error");

  gtk_menu_button_set_label (GTK_MENU_BUTTON (vg->vg_pv_button), pv_text);

  if (n_pv == 0)
    info = g_strdup (T ("Sin volúmenes físicos: márcalos en «Volúmenes físicos»."));
  else
    {
      g_autofree char *s_cap  = format_size (cap);
      g_autofree char *s_used = format_size (used);
      g_autofree char *s_free = format_size (cap - used);

      info = g_strdup_printf (T ("Capacidad %s · En uso %s · Libre %s"),
                              s_cap, s_used, s_free);
    }

  gtk_label_set_text (GTK_LABEL (vg->vg_info), info);
  gtk_widget_set_sensitive (vg->vg_add_lv, cap - used > 0);
}

/* Primer problema que impide considerar válida la configuración. */
static const char *
window_problem (PeWindow *win)
{
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_VG && row_enc_state (row) == ENC_BAD)
        return T ("Hay volúmenes cifrados con una clave inválida "
               "(vacía o que no coincide con su confirmación).");
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG && vg_name_conflict (win, row))
        return T ("Un grupo de volúmenes no tiene nombre o su nombre está repetido.");
    }

  return NULL;
}

static void
window_update_actions (PeWindow *win)
{
  PartRow *sel = window_selected_row (win);
  PartRow *ext = window_extended (win);
  gboolean has_vg = window_first_vg (win) != NULL;
  gboolean is_mbr = win->table_type == TABLE_MBR;
  gboolean mbr_full = is_mbr && window_n_parts (win) >= MBR_MAX_PARTS;
  gboolean in_ext = ext != NULL && sel != NULL && (sel == ext || sel->logical);
  gboolean can_add, can_ext;
  const char *add_tip, *ext_tip;

  /* "Agregar nueva partición": con la extendida (o una lógica) seleccionada
   * crea una lógica dentro de ella; en otro caso, una primaria. */
  if (in_ext && (ext_has_room (win) || window_free_mib (win) <= 0 || mbr_full))
    {
      can_add = ext_has_room (win);
      add_tip = can_add ? T ("Crea una partición lógica dentro de la extendida")
                        : T ("La partición extendida no tiene espacio libre");
    }
  else if (in_ext)
    {
      /* Extendida llena, pero queda espacio libre en el disco */
      can_add = TRUE;
      add_tip = T ("La extendida está llena: crea una partición primaria en el "
                "espacio libre del disco");
    }
  else
    {
      can_add = window_free_mib (win) > 0 && !mbr_full;
      if (mbr_full)
        add_tip = T ("Una tabla MBR admite como máximo 4 particiones primarias "
                  "(la extendida cuenta como una)");
      else if (ext != NULL)
        add_tip = T ("Crea una partición primaria en el espacio libre del disco. "
                  "Para crear una lógica, selecciona antes la extendida");
      else
        add_tip = T ("Crea una partición en el espacio libre del disco");
    }

  gtk_widget_set_sensitive (GTK_WIDGET (win->add_button), can_add);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_button), add_tip);

  /* "Agregar partición extendida": solo existe en tablas MBR. */
  can_ext = is_mbr && ext == NULL && window_free_mib (win) > 0 && !mbr_full;
  if (ext != NULL)
    ext_tip = T ("Ya existe una partición extendida (solo se permite una)");
  else if (mbr_full)
    ext_tip = T ("Una tabla MBR admite como máximo 4 particiones primarias");
  else if (window_free_mib (win) <= 0)
    ext_tip = T ("No hay espacio libre en el disco");
  else
    ext_tip = T ("Crea una partición extendida con todo el espacio libre; "
              "dentro caben las particiones lógicas");

  gtk_widget_set_visible (GTK_WIDGET (win->add_ext_button), is_mbr);
  gtk_widget_set_sensitive (GTK_WIDGET (win->add_ext_button), can_ext);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_ext_button), ext_tip);

  gtk_widget_set_sensitive (GTK_WIDGET (win->del_button),
                            sel != NULL && sel->kind != ROW_VG);

  /* Un solo grupo de volúmenes: con uno creado, el botón se desactiva. */
  gtk_widget_set_sensitive (GTK_WIDGET (win->add_vg_button), !has_vg);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_vg_button),
                               has_vg ? T ("Ya hay un grupo de volúmenes; elimínalo para crear otro")
                                      : T ("Crea un grupo de volúmenes LVM con las particiones «LVM PV» libres"));
  gtk_widget_set_sensitive (GTK_WIDGET (win->del_vg_button),
                            row_selected_vg_id (sel) != 0);

  gtk_widget_set_sensitive (GTK_WIDGET (win->undo_button),
                            win->undo_stack != NULL && win->undo_stack->len > 0);
}

/* Refresca todo lo derivado del modelo. */
static void
window_refresh (PeWindow *win)
{
  const char *problem;

  win->updating++;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG)
        {
          vg_row_update (row);
          continue;
        }

      row_sync_controls (row);
      row_sync_spin (row);
      row_update_view (row);
    }

  if (window_update_sort_keys (win))
    gtk_list_box_invalidate_sort (win->list_box);

  /* Subtítulo del disco: "500 GB (465,76 GiB) - GPT - UEFI". Primero el
   * tamaño comercial (decimal), igual que en la lista de discos; entre
   * paréntesis el tamaño en las unidades con las que trabaja el editor. */
  {
    g_autofree char *binary_size = format_size (win->total_mib);
    g_autofree char *decimal_size = format_decimal_size (win->total_mib);
    g_autofree char *disk_size = g_strdup_printf ("%s (%s)", decimal_size, binary_size);
    g_autofree char *summary = g_strdup_printf ("%s - %s - %s", disk_size,
                                                win->table_type == TABLE_GPT ? "GPT" : "MBR",
                                                win->is_uefi ? "UEFI" : "BIOS Legacy");

    gtk_label_set_text (win->table_label, summary);
  }

  window_rebuild_bar (win);
  window_rebuild_legend (win);
  window_update_actions (win);

  problem = window_save_problem (win);
  if (problem != NULL)
    adw_banner_set_title (win->banner, problem);
  adw_banner_set_revealed (win->banner, problem != NULL);

  win->updating--;

  /* El diseño (o algo derivado de él) cambió: avisar al instalador, que
   * guarda las variables y actualiza el botón "Siguiente". */
  if (win->changed_callback != NULL)
    win->changed_callback (win, win->changed_user_data);
}

/* Alterna vista/edición según la fila seleccionada y avisa a la barra. */
static void
window_sync_selection (PeWindow *win)
{
  PartRow *selrow = window_selected_row (win);
  int index = (selrow != NULL && selrow->kind == ROW_PART)
              ? window_part_seg (win, selrow) : -1;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_VG)
        row_set_editing (row, row == selrow);
    }

  win->updating++;
  if (selrow != NULL && (selrow->kind == ROW_LV || selrow->logical))
    partition_bar_set_selected_sub (win->partition_bar, selrow->id);
  else
    partition_bar_set_selected (win->partition_bar, index);
  window_update_actions (win);
  win->updating--;
}

static void
window_select_row (PeWindow *win, PartRow *row)
{
  win->updating++;
  gtk_list_box_select_row (win->list_box, GTK_LIST_BOX_ROW (row->list_row));
  win->updating--;
  window_sync_selection (win);
}

/* Selecciona la última partición del disco (o nada si no queda ninguna). */
static void
window_select_last_part (PeWindow *win)
{
  guint n = window_n_parts (win);
  PartRow *last = n > 0 ? window_nth_part (win, (int) n - 1) : NULL;

  if (last != NULL)
    {
      window_select_row (win, last);
      return;
    }

  win->updating++;
  gtk_list_box_unselect_all (win->list_box);
  win->updating--;
  window_sync_selection (win);
}

/* --------------------------------------------------------------------- *
 * Señales de los widgets de una fila
 * --------------------------------------------------------------------- */

static void
on_fs_selected (GObject *obj, GParamSpec *pspec, PartRow *row)
{
  PeWindow *win = row->win;
  guint prev_fs, prev_mount, new_fs;
  const char *msg;

  if (win->updating)
    return;

  prev_fs    = row->fs;
  prev_mount = row->mount;
  new_fs     = gtk_drop_down_get_selected (GTK_DROP_DOWN (obj));

  window_push_undo (win, NULL, NULL);

  /* Un volumen físico en uso no puede dejar de serlo si los LV lo necesitan. */
  if (row->kind == ROW_PART && prev_fs == FS_LVM && new_fs != FS_LVM &&
      row->vg_id != 0)
    {
      if (vg_used_mib (win, row->vg_id) >
          vg_capacity_mib (win, row->vg_id) - row->size_mib)
        {
          window_toast (win, T ("Este volumen físico está en uso por volúmenes "
                             "lógicos; elimínalos o agrega otro volumen físico."));
          window_pop_undo (win); /* no hubo cambio */
          window_refresh (win); /* devuelve el desplegable a su valor */
          return;
        }

      row->vg_id = 0;
      window_toast (win, T ("La partición salió del grupo de volúmenes."));
    }

  row->fs = new_fs;
  if (row->existing && (!row->orig_fs_known || new_fs != row->orig_fs))
    row->format = TRUE;   /* otro sistema de archivos: hay que formatear */
  msg = row_enforce_rules (row);

  /* Una lógica MBR no admite LVM PV: las reglas lo revierten y no hay cambio. */
  if (new_fs == FS_LVM && row->fs == prev_fs && row->mount == prev_mount)
    {
      window_pop_undo (win);
      if (msg != NULL)
        window_toast (win, msg);
      window_refresh (win);
      return;
    }

  row_apply_auto_label (row, prev_fs, prev_mount);

  /* Con un grupo de volúmenes ya creado, un nuevo volumen físico entra en él. */
  if (row->kind == ROW_PART && row->fs == FS_LVM && prev_fs != FS_LVM)
    {
      PartRow *vg = window_first_vg (win);

      if (vg != NULL)
        {
          g_autofree char *text = g_strdup_printf (T ("Volumen físico agregado al grupo «%s»."),
                                                    vg->vg_name);

          row->vg_id = vg->vg_id;
          window_toast (win, text);
        }
    }

  if (msg != NULL)
    window_toast (win, msg);

  window_refresh (win);
}

static void
on_mount_selected (GObject *obj, GParamSpec *pspec, PartRow *row)
{
  PeWindow *win = row->win;
  guint sel, prev_fs, prev_mount;
  const char *msg;

  if (win->updating)
    return;

  sel = gtk_drop_down_get_selected (GTK_DROP_DOWN (obj));

  if (sel == MOUNT_EFI && win->table_type == TABLE_MBR)
    {
      window_toast (win, T ("/boot/efi solo se usa con una tabla GPT (UEFI)."));
      window_refresh (win); /* devuelve el desplegable a su valor */
      return;
    }

  prev_fs    = row->fs;
  prev_mount = row->mount;

  window_push_undo (win, NULL, NULL);

  row->mount = sel;

  if (sel == MOUNT_EFI)
    row->fs = FS_FAT32;
  else if (sel != MOUNT_NONE && (row->fs == FS_FAT32 || row->fs == FS_NTFS))
    row->fs = FS_EXT4;

  msg = row_enforce_rules (row);

  /* Etiqueta automática: "/" -> root, "/home" -> home, etc. */
  row_apply_auto_label (row, prev_fs, prev_mount);

  /* Un punto de montaje solo puede usarse una vez (en todo el sistema). */
  if (sel != MOUNT_NONE)
    {
      for (guint i = 0; i < win->rows->len; i++)
        {
          PartRow *other = g_ptr_array_index (win->rows, i);

          if (other != row && other->kind != ROW_VG && other->mount == sel)
            {
              other->mount = MOUNT_NONE;
              row_apply_auto_label (other, other->fs, sel);
            }
        }
    }

  if (msg != NULL)
    window_toast (win, msg);

  window_refresh (win);
}

/* Tamaño (MiB) que pide el SpinButton, ya ajustado a los límites. */
static gint64
row_spin_target (PartRow *row)
{
  double value = gtk_spin_button_get_value (GTK_SPIN_BUTTON (row->spin));
  gint64 mib = (gint64) (value * unit_factor (row->unit) + 0.5);

  return CLAMP (mib, row_min_mib (row), row_max_mib (row));
}

static void
row_apply_spin (PartRow *row)
{
  row_set_size (row, row_spin_target (row));
}

static void
on_spin_changed (GtkSpinButton *spin, PartRow *row)
{
  PeWindow *win = row->win;

  if (win->updating)
    return;

  if (row_spin_target (row) != row->size_mib)
    window_push_undo (win, "spin", row);

  row_apply_spin (row);
  window_refresh (win);
}

static void
on_unit_selected (GObject *obj, GParamSpec *pspec, PartRow *row)
{
  PeWindow *win = row->win;

  if (win->updating)
    return;

  if (gtk_drop_down_get_selected (GTK_DROP_DOWN (obj)) != row->unit)
    window_push_undo (win, "unit", row);

  row->unit = gtk_drop_down_get_selected (GTK_DROP_DOWN (obj));
  row_sync_spin (row);
  row_apply_spin (row);
  window_refresh (win);
}

static void
on_entry_changed (GtkEditable *editable, PartRow *row)
{
  PeWindow *win = row->win;

  if (win->updating)
    return;

  /* La etiqueta siempre va en minúsculas. */
  g_autofree char *lower = g_utf8_strdown (gtk_editable_get_text (editable), -1);

  if (g_strcmp0 (lower, gtk_editable_get_text (editable)) != 0)
    {
      int pos = gtk_editable_get_position (editable);

      win->updating++;
      gtk_editable_set_text (editable, lower);
      gtk_editable_set_position (editable, pos);
      win->updating--;
    }

  if (g_strcmp0 (row->label, lower) != 0)
    window_push_undo (win, "label", row);

  g_free (row->label);
  row->label = g_strdup (lower);
  window_refresh (win);
}

/* "Formatear" de una partición que ya existe en el disco. */
static void
on_format_toggled (GtkCheckButton *check, PartRow *row)
{
  PeWindow *win = row->win;
  gboolean active = gtk_check_button_get_active (check);

  if (win->updating || !row->existing)
    return;

  window_push_undo (win, NULL, NULL);
  row->format = active;

  if (!active)
    {
      /* Conservar: vuelve a su sistema de archivos real y sin cifrado nuevo */
      if (row->orig_fs_known)
        row->fs = row->orig_fs;
      if (row->encrypted)
        {
          row->encrypted = FALSE;
          row_set_secret (&row->password, "");
          row_set_secret (&row->confirm, "");
        }
      row_enforce_rules (row);
    }

  window_refresh (win);
}

/* --- cifrado ------------------------------------------------------------ */

static void
on_enc_switch (GObject *obj, GParamSpec *pspec, PartRow *row)
{
  PeWindow *win = row->win;

  if (win->updating)
    return;

  if (gtk_switch_get_active (GTK_SWITCH (obj)) != row->encrypted)
    window_push_undo (win, NULL, NULL);

  row->encrypted = gtk_switch_get_active (GTK_SWITCH (obj));

  if (!row->encrypted)
    {
      row_set_secret (&row->password, "");
      row_set_secret (&row->confirm, "");
    }

  window_refresh (win);
}

static void
on_pw_changed (GtkEditable *editable, PartRow *row)
{
  PeWindow *win = row->win;

  if (win->updating)
    return;

  window_push_undo (win, "pw", row);

  if (editable == GTK_EDITABLE (row->pw_entry))
    row_set_secret (&row->password, gtk_editable_get_text (editable));
  else
    row_set_secret (&row->confirm, gtk_editable_get_text (editable));

  window_refresh (win);
}

static GtkWidget *
build_encryption_button (PartRow *row)
{
  GtkWidget *popover, *box, *title, *switch_row, *switch_label, *l1, *l2;

  row->enc_button = gtk_menu_button_new ();
  row->enc_content = adw_button_content_new ();
  gtk_menu_button_set_child (GTK_MENU_BUTTON (row->enc_button), row->enc_content);
  gtk_widget_set_halign (row->enc_button, GTK_ALIGN_START);

  popover = gtk_popover_new ();
  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_size_request (box, 290, -1);
  gtk_widget_set_margin_top (box, 12);
  gtk_widget_set_margin_bottom (box, 12);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);

  title = gtk_label_new (T ("Cifrado de disco (LUKS)"));
  gtk_widget_add_css_class (title, "heading");
  gtk_label_set_xalign (GTK_LABEL (title), 0.0);
  gtk_box_append (GTK_BOX (box), title);

  switch_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  switch_label = gtk_label_new (T ("Cifrar este volumen"));
  gtk_label_set_xalign (GTK_LABEL (switch_label), 0.0);
  gtk_widget_set_hexpand (switch_label, TRUE);
  row->enc_switch = gtk_switch_new ();
  gtk_widget_set_valign (row->enc_switch, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (switch_row), switch_label);
  gtk_box_append (GTK_BOX (switch_row), row->enc_switch);
  gtk_box_append (GTK_BOX (box), switch_row);

  l1 = gtk_label_new (T ("Contraseña"));
  gtk_widget_add_css_class (l1, "caption");
  gtk_label_set_xalign (GTK_LABEL (l1), 0.0);
  row->pw_entry = gtk_password_entry_new ();
  gtk_password_entry_set_show_peek_icon (GTK_PASSWORD_ENTRY (row->pw_entry), TRUE);

  l2 = gtk_label_new (T ("Confirmar contraseña"));
  gtk_widget_add_css_class (l2, "caption");
  gtk_label_set_xalign (GTK_LABEL (l2), 0.0);
  row->confirm_entry = gtk_password_entry_new ();
  gtk_password_entry_set_show_peek_icon (GTK_PASSWORD_ENTRY (row->confirm_entry), TRUE);

  row->enc_status = gtk_label_new ("");
  gtk_widget_add_css_class (row->enc_status, "caption");
  gtk_label_set_xalign (GTK_LABEL (row->enc_status), 0.0);
  gtk_label_set_wrap (GTK_LABEL (row->enc_status), TRUE);

  gtk_box_append (GTK_BOX (box), l1);
  gtk_box_append (GTK_BOX (box), row->pw_entry);
  gtk_box_append (GTK_BOX (box), l2);
  gtk_box_append (GTK_BOX (box), row->confirm_entry);
  gtk_box_append (GTK_BOX (box), row->enc_status);

  gtk_popover_set_child (GTK_POPOVER (popover), box);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (row->enc_button), popover);

  g_signal_connect (row->enc_switch,   "notify::active", G_CALLBACK (on_enc_switch), row);
  g_signal_connect (row->pw_entry,     "changed",        G_CALLBACK (on_pw_changed), row);
  g_signal_connect (row->confirm_entry, "changed",       G_CALLBACK (on_pw_changed), row);

  return row->enc_button;
}

/* --------------------------------------------------------------------- *
 * Altas y bajas de filas
 * --------------------------------------------------------------------- */

static void
window_remove_row (PeWindow *win, PartRow *row)
{
  guint pos;

  if (!g_ptr_array_find (win->rows, row, &pos))
    return;

  /* Al quitar una partición su sitio queda libre: las demás no se mueven.
   * Vale igual para las lógicas dentro de la extendida: así las que van
   * detrás siguen donde estaban y se pueden conservar. */
  if (row->kind == ROW_PART)
    {
      PartRow *next = row->logical ? window_next_logical (win, row)
                                   : window_next_part (win, row);

      if (next != NULL)
        next->gap_mib += row->gap_mib + row->size_mib;
    }

  win->updating++;
  gtk_list_box_remove (win->list_box, row->list_row);
  g_ptr_array_remove_index (win->rows, pos); /* libera la PartRow */
  win->updating--;
}

/* Quita el grupo, todos sus volúmenes lógicos y libera sus volúmenes físicos. */
static void
window_delete_vg (PeWindow *win, guint vg_id)
{
  win->updating++;

  for (guint i = win->rows->len; i > 0; i--)
    {
      PartRow *row = g_ptr_array_index (win->rows, i - 1);

      if (row->vg_id != vg_id)
        continue;

      if (row->kind == ROW_PART)
        row->vg_id = 0;
      else
        {
          gtk_list_box_remove (win->list_box, row->list_row);
          g_ptr_array_remove_index (win->rows, i - 1);
        }
    }

  win->updating--;
}

/* Elimina la fila seleccionada (botón o tecla Supr). Después selecciona
 * la última partición; si era un volumen lógico, el último de su grupo; si
 * era una partición lógica MBR, la extendida. */
static void
window_delete_selected (PeWindow *win)
{
  PartRow *row = window_selected_row (win);
  guint vg_id;
  gboolean was_lv, was_logical;

  if (row == NULL)
    return;

  if (row->kind == ROW_VG)
    {
      window_request_delete_vg (win);
      return;
    }

  /* Quitar la extendida quita también todas sus particiones lógicas. */
  if (row->extended)
    {
      guint n = window_n_logicals (win);
      g_autofree char *text = NULL;

      window_push_undo (win, NULL, NULL);

      for (guint i = win->rows->len; i > 0; i--)
        {
          PartRow *other = g_ptr_array_index (win->rows, i - 1);

          if (other->logical)
            window_remove_row (win, other);
        }

      window_remove_row (win, row);
      window_refresh (win);
      window_select_last_part (win);

      if (n > 0)
        text = g_strdup_printf (T ("Partición extendida eliminada junto con sus %u particiones lógicas."), n);
      else
        text = g_strdup (T ("Partición extendida eliminada."));
      window_toast (win, text);
      return;
    }

  if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id != 0 &&
      vg_used_mib (win, row->vg_id) >
      vg_capacity_mib (win, row->vg_id) - row->size_mib)
    {
      window_toast (win, T ("Ese volumen físico lo usan volúmenes lógicos: "
                         "elimínalos o agrega otro volumen físico antes."));
      return;
    }

  vg_id  = row->vg_id;
  was_lv = row->kind == ROW_LV;
  was_logical = row->logical;

  window_push_undo (win, NULL, NULL);
  window_remove_row (win, row);
  window_refresh (win);

  if (was_logical)
    {
      PartRow *ext = window_extended (win);

      if (ext != NULL)
        {
          window_select_row (win, ext);
          return;
        }
    }

  if (was_lv)
    {
      PartRow *next = window_last_lv (win, vg_id);

      if (next == NULL)
        next = window_find_vg (win, vg_id);

      if (next != NULL)
        {
          window_select_row (win, next);
          return;
        }
    }

  window_select_last_part (win);
}

static void
on_del_clicked (GtkButton *button, PeWindow *win)
{
  window_delete_selected (win);
}

static void
on_del_vg_clicked (GtkButton *button, PeWindow *win)
{
  window_request_delete_vg (win);
}

typedef struct
{
  PeWindow *win;
  guint     vg_id;
} VgDeleteData;

static void
vg_delete_data_free (gpointer data, GClosure *closure)
{
  VgDeleteData *d = data;

  g_object_unref (d->win);
  g_free (d);
}

static void
on_delete_vg_response (AdwAlertDialog *dialog, const char *response, VgDeleteData *d)
{
  PeWindow *win = d->win;

  if (g_strcmp0 (response, "delete") != 0 || win->rows == NULL)
    return;

  window_push_undo (win, NULL, NULL);
  window_delete_vg (win, d->vg_id);
  window_refresh (win);
  window_select_last_part (win);
  window_toast (win, T ("Grupo de volúmenes eliminado."));
}

static void
window_request_delete_vg (PeWindow *win)
{
  guint vg_id = row_selected_vg_id (window_selected_row (win));
  PartRow *vg = window_find_vg (win, vg_id);
  guint n_lv;
  VgDeleteData *d;
  AdwAlertDialog *dialog;
  g_autofree char *heading = NULL;
  g_autofree char *body = NULL;

  if (vg == NULL)
    return;

  n_lv = vg_n_lvs (win, vg_id);

  if (n_lv == 0)
    {
      window_push_undo (win, NULL, NULL);
      window_delete_vg (win, vg_id);
      window_refresh (win);
      window_select_last_part (win);
      window_toast (win, T ("Grupo de volúmenes eliminado."));
      return;
    }

  heading = g_strdup_printf (T ("¿Eliminar el grupo de volúmenes «%s»?"), vg->vg_name);
  body = g_strdup_printf (T ("Se eliminarán también sus %u volúmenes lógicos. "
                          "Las particiones LVM PV se conservan y quedan libres. "
                          "No se escribe nada en el disco hasta que inicies la instalación."),
                          n_lv);

  dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (heading, body));
  adw_alert_dialog_add_responses (dialog,
                                    "cancel", T ("Cancelar"),
                                    "delete", T ("Eliminar"),
                                    NULL);
  adw_alert_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");

  d = g_new0 (VgDeleteData, 1);
  d->win = g_object_ref (win);
  d->vg_id = vg_id;
  g_signal_connect_data (dialog, "response", G_CALLBACK (on_delete_vg_response),
                         d, vg_delete_data_free, 0);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (win));
}

/* --------------------------------------------------------------------- *
 * Construcción de filas
 * --------------------------------------------------------------------- */

static GtkWidget *
new_view_label (void)
{
  GtkWidget *label = gtk_label_new ("");

  gtk_label_set_xalign (GTK_LABEL (label), 0.0);
  gtk_label_set_ellipsize (GTK_LABEL (label), PANGO_ELLIPSIZE_END);
  gtk_widget_set_hexpand (label, TRUE);

  return label;
}

static void
setup_cell (PeWindow *win, guint col, GtkWidget *widget)
{
  gtk_widget_set_hexpand (widget, TRUE);
  gtk_widget_set_margin_start (widget, 6);
  gtk_widget_set_margin_end (widget, 6);
  gtk_size_group_add_widget (win->col_groups[col], widget);
}

static GtkWidget *
make_cell (PeWindow *win, guint col, GtkWidget *view, GtkWidget *edit)
{
  GtkWidget *stack = gtk_stack_new ();

  gtk_stack_add_named (GTK_STACK (stack), view, "view");
  gtk_stack_add_named (GTK_STACK (stack), edit, "edit");
  gtk_stack_set_visible_child_name (GTK_STACK (stack), "view");
  setup_cell (win, col, stack);

  return stack;
}

/* --- reordenar particiones con el mouse ------------------------------- */

static void
drop_clear_indicators (PeWindow *win)
{
  if (win->rows == NULL)
    return;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      gtk_widget_remove_css_class (row->list_row, "pe-drop-before");
      gtk_widget_remove_css_class (row->list_row, "pe-drop-after");
    }
}

/* Partición que sirve de referencia al soltar sobre `row`: ella misma, o el
 * primer volumen físico del grupo si se suelta sobre un grupo o un LV. */
static PartRow *
drop_anchor (PeWindow *win, PartRow *row)
{
  /* Soltar sobre una lógica equivale a soltar sobre su extendida. */
  if (row->logical)
    return window_extended (win);

  if (row->kind == ROW_PART)
    return row;

  return window_first_pv (win, row->vg_id);
}

static gboolean
drop_is_before (PartRow *row, double y)
{
  return row->kind == ROW_PART && !row->logical &&
         y < gtk_widget_get_height (row->list_row) / 2.0;
}

static GdkContentProvider *
on_row_drag_prepare (GtkDragSource *source, double x, double y, PartRow *row)
{
  if (row->extended || row->logical)
    return NULL; /* la extendida y sus lógicas no se reordenan */

  return gdk_content_provider_new_typed (G_TYPE_STRING, "pe-partition");
}

static void
on_row_drag_begin (GtkDragSource *source, GdkDrag *drag, PartRow *row)
{
  GdkPaintable *paintable = gtk_widget_paintable_new (row->list_row);

  row->win->drag_row = row;
  gtk_drag_icon_set_from_paintable (drag, paintable, 24, 12);
  g_object_unref (paintable);
}

static void
on_row_drag_end (GtkDragSource *source, GdkDrag *drag, gboolean delete_data, PartRow *row)
{
  row->win->drag_row = NULL;
  drop_clear_indicators (row->win);
}

static GdkDragAction
on_row_drop_motion (GtkDropTarget *target, double x, double y, PartRow *row)
{
  PeWindow *win = row->win;
  PartRow *anchor = win->drag_row != NULL ? drop_anchor (win, row) : NULL;

  drop_clear_indicators (win);

  if (anchor == NULL || anchor == win->drag_row)
    return 0;

  gtk_widget_add_css_class (row->list_row,
                            drop_is_before (row, y) ? "pe-drop-before"
                                                    : "pe-drop-after");
  return GDK_ACTION_MOVE;
}

static void
on_row_drop_leave (GtkDropTarget *target, PartRow *row)
{
  drop_clear_indicators (row->win);
}

/* Mueve `drag` justo antes/después de `anchor` en el orden del disco. Si el
 * ancla es la extendida, "después" significa tras todas sus lógicas. */
static void
window_move_partition (PeWindow *win, PartRow *drag, PartRow *anchor, gboolean before)
{
  guint from, to;

  if (!g_ptr_array_find (win->rows, drag, &from))
    return;

  g_ptr_array_steal_index (win->rows, from);

  if (!g_ptr_array_find (win->rows, anchor, &to))
    {
      g_ptr_array_add (win->rows, drag);
      return;
    }

  if (anchor->extended && !before)
    {
      while (to + 1 < win->rows->len &&
             ((PartRow *) g_ptr_array_index (win->rows, to + 1))->logical)
        to++;
    }

  g_ptr_array_insert (win->rows, before ? (gint) to : (gint) to + 1, drag);
}

static gboolean
on_row_drop (GtkDropTarget *target, const GValue *value, double x, double y, PartRow *row)
{
  PeWindow *win = row->win;
  PartRow *drag = win->drag_row;
  PartRow *anchor = drag != NULL ? drop_anchor (win, row) : NULL;

  drop_clear_indicators (win);

  if (drag == NULL || anchor == NULL || anchor == drag)
    return FALSE;

  window_push_undo (win, NULL, NULL);
  window_move_partition (win, drag, anchor, drop_is_before (row, y));
  window_refresh (win);
  window_select_row (win, drag);

  return TRUE;
}

static PartRow *
row_alloc (PeWindow *win, RowKind kind, guint vg_id)
{
  PartRow *row = g_new0 (PartRow, 1);

  row->win      = win;
  row->kind     = kind;
  row->id       = (guint) win->next_seq++;
  row->vg_id    = vg_id;
  row->label    = g_strdup ("");
  row->password = g_strdup ("");
  row->confirm  = g_strdup ("");

  /* La clave real la calcula window_update_sort_keys(). */
  row->sort_key = 0;

  return row;
}

static void
row_attach (PeWindow *win, PartRow *row, GtkWidget *box)
{
  row->list_row = gtk_list_box_row_new ();
  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row->list_row), box);
  g_object_set_data (G_OBJECT (row->list_row), "pe-row", row);

  /* Cualquier fila acepta que se suelte una partición encima. */
  {
    GtkDropTarget *target = gtk_drop_target_new (G_TYPE_STRING, GDK_ACTION_MOVE);

    g_signal_connect (target, "motion", G_CALLBACK (on_row_drop_motion), row);
    g_signal_connect (target, "leave",  G_CALLBACK (on_row_drop_leave),  row);
    g_signal_connect (target, "drop",   G_CALLBACK (on_row_drop),        row);
    gtk_widget_add_controller (row->list_row, GTK_EVENT_CONTROLLER (target));
  }

  g_ptr_array_add (win->rows, row);
  gtk_list_box_append (win->list_box, row->list_row);
}

/* Partición del disco (ROW_PART) o volumen lógico (ROW_LV). */
static PartRow *
window_add_data_row (PeWindow       *win,
                     RowKind         kind,
                     guint           vg_id,
                     guint           fs,
                     guint           mount,
                     gint64          size_mib,
                     const char     *label,
                     const GdkRGBA  *color)
{
  PartRow *row = row_alloc (win, kind, vg_id);
  gboolean is_lv = kind == ROW_LV;
  GtkWidget *box, *size_edit, *name_box, *handle;
  GtkAdjustment *adj;

  row->fs       = fs;
  row->mount    = mount;
  row->size_mib = size_mib;
  row->unit     = size_mib >= 1024 ? 1 : 0;
  g_free (row->label);
  row->label    = g_strdup (label != NULL ? label : "");
  if (color != NULL)
    row->color  = *color;

  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_widget_set_margin_top (box, 8);
  gtk_widget_set_margin_bottom (box, 8);

  /* Nombre (siempre texto; se calcula en row_update_view).
   * Las particiones llevan un asa para arrastrarlas y reordenarlas. */
  name_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  handle = gtk_image_new_from_icon_name ("list-drag-handle-symbolic");
  row->handle = handle;
  gtk_widget_add_css_class (handle, "pe-handle");
  if (kind == ROW_PART)
    {
      GtkDragSource *drag = gtk_drag_source_new ();

      gtk_drag_source_set_actions (drag, GDK_ACTION_MOVE);
      g_signal_connect (drag, "prepare",    G_CALLBACK (on_row_drag_prepare), row);
      g_signal_connect (drag, "drag-begin", G_CALLBACK (on_row_drag_begin),   row);
      g_signal_connect (drag, "drag-end",   G_CALLBACK (on_row_drag_end),     row);
      gtk_widget_add_controller (handle, GTK_EVENT_CONTROLLER (drag));
      gtk_widget_set_cursor_from_name (handle, "grab");
      gtk_widget_set_tooltip_text (handle, T ("Arrastra para cambiar el orden"));
    }
  else
    gtk_widget_set_opacity (handle, 0.0); /* solo para alinear la columna */
  gtk_box_append (GTK_BOX (name_box), handle);

  row->name_label = gtk_label_new ("");
  gtk_label_set_xalign (GTK_LABEL (row->name_label), 0.0);
  gtk_box_append (GTK_BOX (name_box), row->name_label);
  setup_cell (win, COL_NAME, name_box);
  gtk_box_append (GTK_BOX (box), name_box);

  /* Sistema de archivos (un LV no admite FAT32, NTFS ni LVM PV) */
  row->fs_view = new_view_label ();
  row->fs_drop = gtk_drop_down_new_from_strings (is_lv ? LV_FS_NAMES : FS_NAMES);
  gtk_widget_set_halign (row->fs_drop, GTK_ALIGN_START);
  {
    GtkWidget *fs_edit = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);

    gtk_box_append (GTK_BOX (fs_edit), row->fs_drop);
    if (kind == ROW_PART)
      {
        row->format_check = gtk_check_button_new_with_label (T ("Formatear"));
        gtk_widget_set_tooltip_text (row->format_check,
                                     T ("Desmarcado: la partición se usa tal cual, "
                                     "conservando sus datos"));
        gtk_widget_set_visible (row->format_check, FALSE);
        gtk_box_append (GTK_BOX (fs_edit), row->format_check);
        g_signal_connect (row->format_check, "toggled",
                          G_CALLBACK (on_format_toggled), row);
      }
    row->stacks[COL_FS] = make_cell (win, COL_FS, row->fs_view, fs_edit);
  }
  gtk_box_append (GTK_BOX (box), row->stacks[COL_FS]);

  /* Punto de montaje (un LV no puede ir en /boot ni /boot/efi) */
  row->mount_view = new_view_label ();
  {
    /* Misma lista, con "Ninguno" en el idioma actual (el resto son rutas) */
    const char *const *names = is_lv ? LV_MOUNT_NAMES : MOUNT_NAMES;
    guint n = g_strv_length ((char **) names);
    g_autofree const char **translated = g_new0 (const char *, n + 1);

    for (guint i = 0; i < n; i++)
      translated[i] = i == MOUNT_NONE ? T (names[i]) : names[i];

    row->mount_drop = gtk_drop_down_new_from_strings (translated);
  }
  gtk_widget_set_halign (row->mount_drop, GTK_ALIGN_START);
  row->stacks[COL_MOUNT] = make_cell (win, COL_MOUNT, row->mount_view, row->mount_drop);
  gtk_box_append (GTK_BOX (box), row->stacks[COL_MOUNT]);

  /* Etiqueta (siempre en minúsculas) */
  row->label_view = new_view_label ();
  row->entry = gtk_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (row->entry), "etiqueta");
  gtk_entry_set_max_length (GTK_ENTRY (row->entry), 16);
  gtk_editable_set_width_chars (GTK_EDITABLE (row->entry), 10);
  gtk_widget_set_halign (row->entry, GTK_ALIGN_START);
  row->stacks[COL_LABEL] = make_cell (win, COL_LABEL, row->label_view, row->entry);
  gtk_box_append (GTK_BOX (box), row->stacks[COL_LABEL]);

  /* Tamaño: SpinButton + unidad (MiB / GiB) */
  row->size_view = new_view_label ();
  size_edit = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 4);
  gtk_widget_set_halign (size_edit, GTK_ALIGN_START);
  adj = gtk_adjustment_new (1.0, 0.0, 1.0, 1.0, 10.0, 0.0);
  row->spin = gtk_spin_button_new (adj, 1.0, 2);
  gtk_spin_button_set_numeric (GTK_SPIN_BUTTON (row->spin), TRUE);
  gtk_editable_set_width_chars (GTK_EDITABLE (row->spin), 7);
  row->unit_drop = gtk_drop_down_new_from_strings (UNIT_NAMES);
  gtk_box_append (GTK_BOX (size_edit), row->spin);
  gtk_box_append (GTK_BOX (size_edit), row->unit_drop);
  row->stacks[COL_SIZE] = make_cell (win, COL_SIZE, row->size_view, size_edit);
  gtk_box_append (GTK_BOX (box), row->stacks[COL_SIZE]);

  /* Encriptación: botón con popover (interruptor + contraseña + confirmación) */
  row->enc_view = new_view_label ();
  row->stacks[COL_ENC] = make_cell (win, COL_ENC, row->enc_view,
                                    build_encryption_button (row));
  gtk_box_append (GTK_BOX (box), row->stacks[COL_ENC]);

  g_signal_connect (row->fs_drop,    "notify::selected", G_CALLBACK (on_fs_selected),    row);
  g_signal_connect (row->mount_drop, "notify::selected", G_CALLBACK (on_mount_selected), row);
  g_signal_connect (row->unit_drop,  "notify::selected", G_CALLBACK (on_unit_selected),  row);
  g_signal_connect (row->spin,       "value-changed",    G_CALLBACK (on_spin_changed),   row);
  g_signal_connect (row->entry,      "changed",          G_CALLBACK (on_entry_changed),  row);

  row_attach (win, row, box);

  return row;
}

/* --- grupos de volúmenes ------------------------------------------------ */

/* Marcar/desmarcar un volumen físico en el popover de un grupo. */
static void
on_pv_toggled (GtkCheckButton *check, PartRow *vg)
{
  PeWindow *win = vg->win;
  PartRow *pv = g_object_get_data (G_OBJECT (check), "pv-row");
  gboolean active = gtk_check_button_get_active (check);

  if (win->updating || pv == NULL || !g_ptr_array_find (win->rows, pv, NULL))
    return;

  if (active)
    {
      window_push_undo (win, NULL, NULL);
      pv->vg_id = vg->vg_id;
    }
  else
    {
      if (vg_used_mib (win, vg->vg_id) >
          vg_capacity_mib (win, vg->vg_id) - pv->size_mib)
        {
          win->updating++;
          gtk_check_button_set_active (check, TRUE);
          win->updating--;
          window_toast (win, T ("No se puede quitar: los volúmenes lógicos "
                             "ocupan ese espacio."));
          return;
        }

      window_push_undo (win, NULL, NULL);
      pv->vg_id = 0;
    }

  window_refresh (win);
}

static void
vg_rebuild_pv_list (PartRow *vg)
{
  PeWindow *win = vg->win;
  GtkWidget *child;
  guint shown = 0;

  while ((child = gtk_widget_get_first_child (vg->vg_pv_box)) != NULL)
    gtk_box_remove (GTK_BOX (vg->vg_pv_box), child);

  child = gtk_label_new (T ("Marca las particiones «LVM PV» que forman este grupo."));
  gtk_widget_add_css_class (child, "caption");
  gtk_label_set_xalign (GTK_LABEL (child), 0.0);
  gtk_label_set_wrap (GTK_LABEL (child), TRUE);
  gtk_box_append (GTK_BOX (vg->vg_pv_box), child);

  win->updating++;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *pv = g_ptr_array_index (win->rows, i);
      g_autofree char *size = NULL;
      g_autofree char *text = NULL;
      GtkWidget *check;

      if (pv->kind != ROW_PART || pv->fs != FS_LVM)
        continue;
      if (pv->vg_id != 0 && pv->vg_id != vg->vg_id)
        continue; /* pertenece a otro grupo */

      size = format_size (pv->size_mib);
      {
        g_autofree char *device = part_device_name (win, row_device_number (pv));

        text = g_strdup_printf ("%s · %s", device, size);
      }

      check = gtk_check_button_new_with_label (text);
      gtk_check_button_set_active (GTK_CHECK_BUTTON (check), pv->vg_id == vg->vg_id);
      g_object_set_data (G_OBJECT (check), "pv-row", pv);
      g_signal_connect (check, "toggled", G_CALLBACK (on_pv_toggled), vg);
      gtk_box_append (GTK_BOX (vg->vg_pv_box), check);
      shown++;
    }

  win->updating--;

  if (shown == 0)
    {
      child = gtk_label_new (T ("No hay volúmenes físicos libres. Crea una "
                             "partición con sistema de archivos «LVM PV»."));
      gtk_widget_add_css_class (child, "dim-label");
      gtk_label_set_xalign (GTK_LABEL (child), 0.0);
      gtk_label_set_wrap (GTK_LABEL (child), TRUE);
      gtk_box_append (GTK_BOX (vg->vg_pv_box), child);
    }
}

static void
on_vg_popover_show (GtkWidget *popover, PartRow *vg)
{
  vg_rebuild_pv_list (vg);
}

/* El nombre de un VG solo admite letras, números y + _ . - (como en LVM). */
static void
on_vg_name_changed (GtkEditable *editable, PartRow *vg)
{
  PeWindow *win = vg->win;
  const char *text;
  GString *clean;

  if (win->updating)
    return;

  text = gtk_editable_get_text (editable);
  clean = g_string_new (NULL);

  for (const char *p = text; *p != '\0'; p++)
    {
      char c = *p;

      if (g_ascii_isalnum (c) || c == '+' || c == '_' || c == '.' ||
          (c == '-' && clean->len > 0))
        g_string_append_c (clean, c);
    }

  if (strcmp (clean->str, text) != 0)
    {
      int pos = gtk_editable_get_position (editable);

      win->updating++;
      gtk_editable_set_text (editable, clean->str);
      gtk_editable_set_position (editable, MIN (pos, (int) clean->len));
      win->updating--;
    }

  if (g_strcmp0 (vg->vg_name, clean->str) != 0)
    window_push_undo (win, "vgname", vg);

  g_free (vg->vg_name);
  vg->vg_name = g_string_free (clean, FALSE);

  window_refresh (win);
}

static void
on_add_lv_clicked (GtkButton *button, PartRow *vg)
{
  PeWindow *win = vg->win;
  gint64 free_mib = vg_free_mib (win, vg->vg_id);
  GdkRGBA lv_color;
  PartRow *lv;

  if (free_mib <= 0)
    {
      window_toast (win, T ("El grupo no tiene espacio libre: agrega un volumen "
                         "físico o reduce otro volumen lógico."));
      return;
    }

  window_push_undo (win, NULL, NULL);
  lv_color = window_pick_lv_color (win);

  lv = window_add_data_row (win, ROW_LV, vg->vg_id, FS_EXT4, MOUNT_NONE,
                            MIN (free_mib, (gint64) 1024), "", &lv_color);

  window_refresh (win);
  window_select_row (win, lv);
}

static PartRow *
window_add_vg_row (PeWindow *win, guint vg_id, const char *name)
{
  PartRow *row = row_alloc (win, ROW_VG, vg_id);
  GtkWidget *box, *icon, *title, *popover, *content;

  row->vg_name = g_strdup (name);

  box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_margin_start (box, 12);
  gtk_widget_set_margin_end (box, 12);
  gtk_widget_set_margin_top (box, 8);
  gtk_widget_set_margin_bottom (box, 8);

  icon = gtk_image_new_from_icon_name ("drive-multidisk-symbolic");
  gtk_box_append (GTK_BOX (box), icon);

  title = gtk_label_new (T ("Grupo de volúmenes"));
  gtk_widget_add_css_class (title, "heading");
  gtk_box_append (GTK_BOX (box), title);

  row->vg_entry = gtk_entry_new ();
  gtk_entry_set_max_length (GTK_ENTRY (row->vg_entry), 16);
  gtk_editable_set_width_chars (GTK_EDITABLE (row->vg_entry), 12);
  gtk_widget_set_tooltip_text (row->vg_entry, T ("Nombre del grupo (letras, números y + _ . -)"));
  gtk_box_append (GTK_BOX (box), row->vg_entry);

  /* Volúmenes físicos: popover con una casilla por cada partición LVM PV. */
  row->vg_pv_button = gtk_menu_button_new ();
  gtk_menu_button_set_label (GTK_MENU_BUTTON (row->vg_pv_button), T ("Volúmenes físicos"));
  popover = gtk_popover_new ();
  row->vg_pv_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_size_request (row->vg_pv_box, 280, -1);
  gtk_widget_set_margin_top (row->vg_pv_box, 12);
  gtk_widget_set_margin_bottom (row->vg_pv_box, 12);
  gtk_widget_set_margin_start (row->vg_pv_box, 12);
  gtk_widget_set_margin_end (row->vg_pv_box, 12);
  gtk_popover_set_child (GTK_POPOVER (popover), row->vg_pv_box);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (row->vg_pv_button), popover);
  gtk_box_append (GTK_BOX (box), row->vg_pv_button);

  row->vg_info = gtk_label_new ("");
  gtk_widget_add_css_class (row->vg_info, "dim-label");
  gtk_widget_set_hexpand (row->vg_info, TRUE);
  gtk_widget_set_halign (row->vg_info, GTK_ALIGN_END);
  gtk_label_set_xalign (GTK_LABEL (row->vg_info), 1.0);
  gtk_label_set_ellipsize (GTK_LABEL (row->vg_info), PANGO_ELLIPSIZE_END);
  gtk_box_append (GTK_BOX (box), row->vg_info);

  row->vg_add_lv = gtk_button_new ();
  content = adw_button_content_new ();
  adw_button_content_set_icon_name (ADW_BUTTON_CONTENT (content), "list-add-symbolic");
  adw_button_content_set_label (ADW_BUTTON_CONTENT (content), T ("Volumen lógico"));
  gtk_button_set_child (GTK_BUTTON (row->vg_add_lv), content);
  gtk_widget_set_tooltip_text (row->vg_add_lv,
                               T ("Agrega un volumen lógico con el espacio libre del grupo"));
  gtk_box_append (GTK_BOX (box), row->vg_add_lv);

  g_signal_connect (row->vg_entry,  "changed", G_CALLBACK (on_vg_name_changed), row);
  g_signal_connect (popover,        "show",    G_CALLBACK (on_vg_popover_show), row);
  g_signal_connect (row->vg_add_lv, "clicked", G_CALLBACK (on_add_lv_clicked),  row);

  row_attach (win, row, box);
  gtk_widget_add_css_class (row->list_row, "pe-vg-row");

  return row;
}

static void
window_clear_rows (PeWindow *win)
{
  win->updating++;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      gtk_list_box_remove (win->list_box, row->list_row);
    }
  g_ptr_array_set_size (win->rows, 0);
  win->next_seq = 1;
  win->next_vg_id = 1;

  win->updating--;
}

/* Añade una partición del diseño inicial. */
static void
window_add_initial (PeWindow *win, guint fs, guint mount, gint64 mib)
{
  guint n = window_n_parts (win);

  if (mib <= 0)
    return;

  window_add_data_row (win, ROW_PART, 0, fs, mount, mib,
                       auto_label (fs, mount),
                       &PALETTE[n % G_N_ELEMENTS (PALETTE)]);
}

/* Diseño de partida, proporcional al disco real:
 *   UEFI  -> tabla GPT: /boot/efi (FAT32) + swap + / [+ /home]
 *   BIOS  -> tabla MBR:                     swap + / [+ /home]
 * Es solo una propuesta: el usuario puede cambiarlo todo. */
static void
window_load_initial (PeWindow *win)
{
  const gint64 GIB = 1024;
  gint64 left = win->total_mib;
  gint64 efi, swap, root;

  window_clear_rows (win);
  win->table_type = win->is_uefi ? TABLE_GPT : TABLE_MBR;

  efi = win->is_uefi ? MIN (GIB, left / 4) : 0;
  left -= efi;

  /* Swap solo si el disco tiene sitio de sobra */
  swap = left >= 24 * GIB ? 2 * GIB : 0;
  left -= swap;

  /* Con disco suficiente se separa /home; si no, todo para la raíz */
  if (left >= 60 * GIB)
    root = CLAMP (left / 3, 30 * GIB, 100 * GIB);
  else if (left >= 28 * GIB)
    root = 20 * GIB;
  else
    root = left;

  window_add_initial (win, FS_FAT32, MOUNT_EFI, efi);
  window_add_initial (win, FS_SWAP, MOUNT_NONE, swap);
  window_add_initial (win, FS_EXT4, index_of (MOUNT_NAMES, "/"), root);
  window_add_initial (win, FS_EXT4, index_of (MOUNT_NAMES, "/home"), left - root);

  window_refresh (win);
  window_sync_selection (win);
}

/* --------------------------------------------------------------------- *
 * Deshacer: cada cambio guarda una foto del estado ANTERIOR; "Deshacer
 * cambio" restaura la última foto (solo el último cambio, no todo).
 * --------------------------------------------------------------------- */

typedef struct
{
  RowKind   kind;
  guint     id;
  guint     fs;
  guint     mount;
  gint64    size_mib;
  guint     unit;
  char     *label;
  GdkRGBA   color;
  guint     vg_id;
  char     *vg_name;
  gboolean  encrypted;
  char     *password;
  char     *confirm;
  gboolean  extended;
  gboolean  logical;

  gboolean  existing;
  guint     orig_index;
  int       orig_number;
  gint64    orig_size_mib;
  guint     orig_fs;
  gboolean  orig_fs_known;
  char     *orig_fs_name;
  gboolean  orig_extended;
  gboolean  orig_logical;
  gboolean  format;
  gint64    gap_mib;
  gint64    orig_gap_mib;
  gint64    orig_start_mib;
} RowSnap;

struct _Snapshot
{
  TableType table_type;
  gint64    next_seq;
  guint     next_vg_id;
  guint     selected_id;  /* fila seleccionada (0 = ninguna) */
  GArray   *rows;         /* RowSnap, en el orden del disco */
};

static void
row_snap_clear (gpointer data)
{
  RowSnap *s = data;

  g_free (s->label);
  g_free (s->vg_name);
  g_free (s->orig_fs_name);
  wipe_string (s->password);
  wipe_string (s->confirm);
  g_free (s->password);
  g_free (s->confirm);
}

static void
snapshot_free (gpointer data)
{
  Snapshot *snap = data;

  if (snap == NULL)
    return;

  g_array_unref (snap->rows);
  g_free (snap);
}

static Snapshot *
snapshot_take (PeWindow *win)
{
  Snapshot *snap = g_new0 (Snapshot, 1);
  PartRow *sel = window_selected_row (win);

  snap->table_type  = win->table_type;
  snap->next_seq    = win->next_seq;
  snap->next_vg_id  = win->next_vg_id;
  snap->selected_id = sel != NULL ? sel->id : 0;
  snap->rows = g_array_new (FALSE, TRUE, sizeof (RowSnap));
  g_array_set_clear_func (snap->rows, row_snap_clear);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      RowSnap s;

      memset (&s, 0, sizeof s);
      s.kind      = row->kind;
      s.id        = row->id;
      s.fs        = row->fs;
      s.mount     = row->mount;
      s.size_mib  = row->size_mib;
      s.unit      = row->unit;
      s.label     = g_strdup (row->label != NULL ? row->label : "");
      s.color     = row->color;
      s.vg_id     = row->vg_id;
      s.vg_name   = g_strdup (row->vg_name);
      s.encrypted = row->encrypted;
      s.password  = g_strdup (row->password != NULL ? row->password : "");
      s.confirm   = g_strdup (row->confirm != NULL ? row->confirm : "");
      s.extended  = row->extended;
      s.logical   = row->logical;
      s.existing      = row->existing;
      s.orig_index    = row->orig_index;
      s.orig_number   = row->orig_number;
      s.orig_size_mib = row->orig_size_mib;
      s.orig_fs       = row->orig_fs;
      s.orig_fs_known = row->orig_fs_known;
      s.orig_fs_name  = g_strdup (row->orig_fs_name);
      s.orig_extended = row->orig_extended;
      s.orig_logical  = row->orig_logical;
      s.format        = row->format;
      s.gap_mib       = row->gap_mib;
      s.orig_gap_mib  = row->orig_gap_mib;
      s.orig_start_mib = row->orig_start_mib;
      g_array_append_val (snap->rows, s);
    }

  return snap;
}

static void
window_trim_undo (PeWindow *win)
{
  while (win->undo_stack->len > UNDO_LIMIT)
    g_ptr_array_remove_index (win->undo_stack, 0);
}

/* Guarda el estado actual ANTES de un cambio. Con `key` (y el mismo `owner`)
 * las ediciones seguidas —teclear una etiqueta, mover un SpinButton— se
 * fusionan en un único paso. */
static void
window_push_undo (PeWindow *win, const char *key, gpointer owner)
{
  if (win->undo_stack == NULL)
    return;

  if (key != NULL && win->undo_key != NULL &&
      strcmp (key, win->undo_key) == 0 && owner == win->undo_owner &&
      win->undo_stack->len > 0)
    return;

  g_ptr_array_add (win->undo_stack, snapshot_take (win));
  window_trim_undo (win);

  win->undo_key = key;
  win->undo_owner = owner;
  window_update_actions (win);
}

/* Descarta la última foto (el cambio se canceló antes de aplicarse). */
static void
window_pop_undo (PeWindow *win)
{
  if (win->undo_stack == NULL || win->undo_stack->len == 0)
    return;

  g_ptr_array_remove_index (win->undo_stack, win->undo_stack->len - 1);
  win->undo_key = NULL;
  win->undo_owner = NULL;
  window_update_actions (win);
}

/* Un arrastre de la barra empezó: se guardó el estado previo, pero solo
 * cuenta como paso si el arrastre llega a cambiar algo. */
static void
window_commit_drag_undo (PeWindow *win)
{
  if (win->drag_snapshot == NULL)
    return;

  g_ptr_array_add (win->undo_stack, g_steal_pointer (&win->drag_snapshot));
  window_trim_undo (win);

  win->undo_key = NULL;
  win->undo_owner = NULL;
  window_update_actions (win);
}

static void
window_restore (PeWindow *win, Snapshot *snap)
{
  PartRow *sel;

  win->updating++;
  window_clear_rows (win);
  win->drag_row = NULL;
  g_clear_pointer (&win->drag_snapshot, snapshot_free);

  for (guint i = 0; i < snap->rows->len; i++)
    {
      RowSnap *s = &g_array_index (snap->rows, RowSnap, i);
      PartRow *row;

      if (s->kind == ROW_VG)
        row = window_add_vg_row (win, s->vg_id, s->vg_name != NULL ? s->vg_name : "");
      else
        {
          row = window_add_data_row (win, s->kind, s->vg_id, s->fs, s->mount,
                                     s->size_mib, s->label, &s->color);
          row->unit      = s->unit;
          row->extended  = s->extended;
          row->logical   = s->logical;
          row->encrypted = s->encrypted;
          row_set_secret (&row->password, s->password);
          row_set_secret (&row->confirm, s->confirm);

          row->existing      = s->existing;
          row->orig_index    = s->orig_index;
          row->orig_number   = s->orig_number;
          row->orig_size_mib = s->orig_size_mib;
          row->orig_fs       = s->orig_fs;
          row->orig_fs_known = s->orig_fs_known;
          g_free (row->orig_fs_name);
          row->orig_fs_name  = g_strdup (s->orig_fs_name);
          row->orig_extended = s->orig_extended;
          row->orig_logical  = s->orig_logical;
          row->format        = s->format;
          row->gap_mib       = s->gap_mib;
          row->orig_gap_mib  = s->orig_gap_mib;
          row->orig_start_mib = s->orig_start_mib;
        }

      row->id = s->id;
    }

  win->next_seq    = snap->next_seq;
  win->next_vg_id  = snap->next_vg_id;
  win->table_type  = snap->table_type;
  win->updating--;

  window_refresh (win);

  sel = window_find_by_id (win, snap->selected_id);
  if (sel != NULL)
    window_select_row (win, sel);
  else
    {
      win->updating++;
      gtk_list_box_unselect_all (win->list_box);
      win->updating--;
      window_sync_selection (win);
    }
}

/* "Deshacer cambio": vuelve al estado anterior al ÚLTIMO cambio. */
static void
window_undo (PeWindow *win)
{
  Snapshot *snap;

  if (win->undo_stack->len == 0)
    {
      window_toast (win, T ("No hay cambios que deshacer."));
      return;
    }

  snap = g_ptr_array_steal_index (win->undo_stack, win->undo_stack->len - 1);
  win->undo_key = NULL;
  win->undo_owner = NULL;

  window_restore (win, snap);
  snapshot_free (snap);

  window_toast (win, T ("Último cambio deshecho."));
}

/* Orden de la lista: particiones, luego cada grupo seguido de sus LV. */
static int
list_sort_func (GtkListBoxRow *a, GtkListBoxRow *b, gpointer user_data)
{
  PartRow *ra = g_object_get_data (G_OBJECT (a), "pe-row");
  PartRow *rb = g_object_get_data (G_OBJECT (b), "pe-row");

  if (ra == NULL || rb == NULL)
    return 0;
  if (ra->sort_key < rb->sort_key)
    return -1;

  return ra->sort_key > rb->sort_key ? 1 : 0;
}

/* --------------------------------------------------------------------- *
 * Señales de la ventana
 * --------------------------------------------------------------------- */

static void
on_row_selected (GtkListBox *box, GtkListBoxRow *list_row, PeWindow *win)
{
  if (win->updating)
    return;

  window_sync_selection (win);
}

static void
on_bar_selection_changed (PartitionBar *bar, int index, PeWindow *win)
{
  PartRow *row;

  if (win->updating)
    return;

  row = window_seg_part (win, index);

  win->updating++;
  if (row != NULL)
    gtk_list_box_select_row (win->list_box, GTK_LIST_BOX_ROW (row->list_row));
  else
    gtk_list_box_unselect_all (win->list_box);
  win->updating--;

  window_sync_selection (win);
}

/* El usuario arrastró el borde de un segmento de la barra. */
static void
on_bar_segment_resized (PartitionBar *bar, int index, double fraction, PeWindow *win)
{
  PartRow *row;
  gint64 min_mib, max_mib, mib;

  if (win->updating || index < 0)
    return;

  row = window_seg_part (win, index);
  if (row == NULL)
    return;

  min_mib = row_min_mib (row);
  max_mib = row_max_mib (row);

  mib = (gint64) (fraction * (double) TOTAL_MIB + 0.5);
  mib = ((mib + RESIZE_STEP_MIB / 2) / RESIZE_STEP_MIB) * RESIZE_STEP_MIB;

  if (mib < RESIZE_STEP_MIB)
    mib = RESIZE_STEP_MIB;
  if (mib < min_mib)
    mib = min_mib;
  if (mib > max_mib)
    mib = max_mib;
  if (mib < 1)
    mib = 1;

  if (mib == row->size_mib)
    return;

  window_commit_drag_undo (win);
  row_set_size (row, mib);
  row->unit = mib >= 1024 ? 1 : 0;

  window_refresh (win);
}

/* El usuario hizo clic en un volumen lógico dentro de la barra. */
static void
on_bar_sub_selected (PartitionBar *bar, guint id, PeWindow *win)
{
  PartRow *row;

  if (win->updating)
    return;

  row = window_find_by_id (win, id);
  if (row != NULL)
    window_select_row (win, row);
}

/* Empieza un arrastre en la barra: guarda el estado previo (un arrastre
 * entero es un único paso de "deshacer"). */
static void
on_bar_resize_started (PartitionBar *bar, PeWindow *win)
{
  if (win->updating)
    return;

  g_clear_pointer (&win->drag_snapshot, snapshot_free);
  win->drag_snapshot = snapshot_take (win);
  win->left_drag_row = NULL;
}

/* El usuario arrastra el borde IZQUIERDO de una partición: su final no se
 * mueve; cambian su inicio (el hueco que queda antes) y su tamaño.
 * `fraction` es la posición pedida del borde respecto al disco (0..1). */
static void
on_bar_segment_left_resized (PartitionBar *bar, int index, double fraction, PeWindow *win)
{
  PartRow *row;
  gint64 prev_end = 0, start, end, new_start, min_mib;

  if (win->updating)
    return;

  /* Al aparecer o desaparecer el hueco, los segmentos cambian de posición
   * durante el arrastre: se recuerda la partición, no el índice. */
  if (win->left_drag_row == NULL)
    win->left_drag_row = window_seg_part (win, index);
  row = win->left_drag_row;

  if (row == NULL || row->kind != ROW_PART || row->logical ||
      !g_ptr_array_find (win->rows, row, NULL))
    return;

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *other = g_ptr_array_index (win->rows, i);

      if (other == row)
        break;
      if (other->kind == ROW_PART && !other->logical)
        prev_end += other->gap_mib + other->size_mib;
    }

  start = prev_end + row->gap_mib;
  end = start + row->size_mib;
  min_mib = MAX (row_min_mib (row), (gint64) 1);

  new_start = (gint64) (fraction * (double) TOTAL_MIB + 0.5);
  new_start = ((new_start + RESIZE_STEP_MIB / 2) / RESIZE_STEP_MIB) * RESIZE_STEP_MIB;
  new_start = CLAMP (new_start, prev_end, MAX (prev_end, end - min_mib));

  /* Pegado al final de la anterior si queda a menos de un paso */
  if (new_start - prev_end < RESIZE_STEP_MIB / 2)
    new_start = prev_end;

  if (new_start == start)
    return;

  window_commit_drag_undo (win);

  /* El final queda fijo: no se usa row_set_size (que mueve el borde derecho) */
  {
    gboolean in_vg = row->fs == FS_LVM && row->vg_id != 0;
    gint64 old_cap = in_vg ? vg_capacity_mib (win, row->vg_id) : 0;

    row->gap_mib  = new_start - prev_end;
    row->size_mib = end - new_start;
    row->unit     = row->size_mib >= 1024 ? 1 : 0;

    if (in_vg)
      vg_rescale_lvs (win, row->vg_id, old_cap, vg_capacity_mib (win, row->vg_id));
  }

  window_refresh (win);
}

/* El usuario arrastró el borde derecho de un bloque interno de la barra:
 * un volumen lógico LVM, o una partición lógica MBR dentro de la extendida.
 * `fraction` es la posición del borde dentro del segmento `index`. */
static void
on_bar_sub_resized (PartitionBar *bar, int index, guint id, double fraction, PeWindow *win)
{
  PartRow *pv, *lv;
  gint64 start, l0, end_mib, mib, max_mib;
  gboolean at_end = fraction >= 0.999;

  if (win->updating)
    return;

  pv = window_seg_part (win, index);
  lv = window_find_by_id (win, id);
  if (pv == NULL || lv == NULL)
    return;

  /* --- partición lógica MBR dentro de la extendida --- */
  if (lv->logical)
    {
      if (!pv->extended)
        return;

      l0 = logical_offset_mib (win, lv);
      end_mib = at_end ? pv->size_mib
                       : (gint64) (fraction * (double) pv->size_mib + 0.5);
      mib = end_mib - l0;

      if (!at_end)
        mib = ((mib + RESIZE_STEP_MIB / 2) / RESIZE_STEP_MIB) * RESIZE_STEP_MIB;

      max_mib = row_max_mib (lv);

      if (mib < RESIZE_STEP_MIB)
        mib = RESIZE_STEP_MIB;
      if (mib > max_mib)
        mib = max_mib;
      if (mib < 1)
        mib = 1;

      if (mib == lv->size_mib)
        return;

      window_commit_drag_undo (win);
      row_set_size (lv, mib);
      lv->unit = mib >= 1024 ? 1 : 0;

      window_refresh (win);
      return;
    }

  /* --- volumen lógico LVM dentro de un volumen físico --- */
  if (lv->kind != ROW_LV)
    return;

  start = pv_offset_mib (win, pv);
  l0 = lv_offset_mib (win, lv);

  end_mib = at_end ? start + pv->size_mib
                   : start + (gint64) (fraction * (double) pv->size_mib + 0.5);
  mib = end_mib - l0;

  if (!at_end)
    mib = ((mib + RESIZE_STEP_MIB / 2) / RESIZE_STEP_MIB) * RESIZE_STEP_MIB;

  max_mib = lv->size_mib + vg_free_mib (win, lv->vg_id);

  if (mib < RESIZE_STEP_MIB)
    mib = RESIZE_STEP_MIB;
  if (mib > max_mib)
    mib = max_mib;
  if (mib < 1)
    mib = 1;

  if (mib == lv->size_mib)
    return;

  window_commit_drag_undo (win);
  lv->size_mib = mib;
  lv->unit = mib >= 1024 ? 1 : 0;

  window_refresh (win);
}

/* "Agregar nueva partición": primaria en el espacio libre del disco o, con
 * la extendida (o una lógica) seleccionada, partición lógica dentro de ella. */
/* `allow_logical`: con la extendida (o una lógica) seleccionada y espacio
 * libre dentro de ella, crea una lógica. Si la extendida está llena, o
 * `allow_logical` es FALSE, crea una primaria en el espacio libre del disco. */
static void
window_add_partition (PeWindow *win, gboolean allow_logical)
{
  PartRow *sel = window_selected_row (win);
  PartRow *ext = window_extended (win);
  /* Una lógica nueva va al sitio libre más grande de la extendida: el del
   * final o, si es mayor, un hueco entre lógicas (gap_owner = la lógica que
   * tiene ese hueco delante; NULL = va al final). */
  PartRow *gap_owner = ext != NULL ? window_largest_logical_gap (win) : NULL;
  gboolean logical = allow_logical && ext != NULL && sel != NULL &&
                     (sel == ext || sel->logical) &&
                     (ext_has_room (win) || window_free_mib (win) <= 0);
  gint64 free_mib;
  GdkRGBA color;
  PartRow *row;

  if (gap_owner != NULL && gap_owner->gap_mib <= ext_free_mib (win))
    gap_owner = NULL;

  free_mib = !logical ? window_free_mib (win)
             : gap_owner != NULL ? gap_owner->gap_mib : ext_free_mib (win);

  if (free_mib <= 0)
    {
      if (logical)
        window_toast (win, T ("La partición extendida no tiene espacio libre: "
                           "agrándala o reduce una partición lógica."));
      return;
    }

  if (!logical && win->table_type == TABLE_MBR &&
      window_n_parts (win) >= MBR_MAX_PARTS)
    {
      window_toast (win, T ("Una tabla MBR admite como máximo 4 particiones primarias. "
                            "Para tener más, deja libre una y crea una partición extendida: "
                            "dentro de ella caben las particiones lógicas que quieras."));
      return;
    }

  window_push_undo (win, NULL, NULL);

  color = window_pick_color (win);
  row = window_add_data_row (win, ROW_PART, 0, FS_EXT4, MOUNT_NONE,
                             MIN (free_mib, (gint64) 1024), "", &color);

  if (logical)
    {
      row->logical = TRUE;

      if (gap_owner != NULL)
        {
          /* Ocupa el principio del hueco, justo antes de la lógica que lo tenía */
          guint from, to;

          if (g_ptr_array_find (win->rows, row, &from))
            {
              g_ptr_array_steal_index (win->rows, from);
              if (!g_ptr_array_find (win->rows, gap_owner, &to))
                to = win->rows->len;
              g_ptr_array_insert (win->rows, (gint) to, row);
            }
          row->gap_mib = 0;
          gap_owner->gap_mib -= row->size_mib;
        }
      else
        window_place_logical (win, row);
    }

  window_refresh (win);
  window_select_row (win, row);
}

static void
on_add_clicked (GtkButton *button, PeWindow *win)
{
  window_add_partition (win, TRUE);
}

/* "Agregar partición extendida" (solo MBR): ocupa todo el espacio libre del
 * disco y cuenta como una de las 4 particiones primarias. */
static void
on_add_ext_clicked (GtkButton *button, PeWindow *win)
{
  gint64 free_mib = window_free_mib (win);
  GdkRGBA color;
  PartRow *row;

  if (win->table_type != TABLE_MBR || window_extended (win) != NULL || free_mib <= 0)
    return;

  if (window_n_parts (win) >= MBR_MAX_PARTS)
    {
      window_toast (win, T ("Una tabla MBR admite como máximo 4 particiones primarias. "
                            "Para tener más, deja libre una y crea una partición extendida: "
                            "dentro de ella caben las particiones lógicas que quieras."));
      return;
    }

  window_push_undo (win, NULL, NULL);

  color = window_pick_color (win);
  row = window_add_data_row (win, ROW_PART, 0, FS_EXT4, MOUNT_NONE,
                             free_mib, "", &color);
  row->extended = TRUE;

  window_refresh (win);
  window_select_row (win, row);
  window_toast (win, T ("Partición extendida creada. Con ella seleccionada, "
                     "«Agregar nueva partición» crea particiones lógicas."));
}

static void
on_add_vg_clicked (GtkButton *button, PeWindow *win)
{
  guint n_free = window_n_free_pvs (win);
  guint vg_id;
  g_autofree char *name = NULL;
  g_autofree char *msg = NULL;
  PartRow *vg;

  if (window_first_vg (win) != NULL)
    return; /* un solo grupo de volúmenes */

  if (n_free == 0)
    {
      window_toast (win, T ("Primero crea una partición con el sistema de archivos "
                         "«LVM PV»: será el volumen físico del grupo."));
      return;
    }

  for (guint n = 0; name == NULL; n++)
    {
      g_autofree char *candidate = g_strdup_printf ("vg%u", n);
      gboolean taken = FALSE;

      for (guint i = 0; i < win->rows->len && !taken; i++)
        {
          PartRow *other = g_ptr_array_index (win->rows, i);

          taken = other->kind == ROW_VG && strcmp (other->vg_name, candidate) == 0;
        }

      if (!taken)
        name = g_steal_pointer (&candidate);
    }

  window_push_undo (win, NULL, NULL);
  vg_id = win->next_vg_id++;
  vg = window_add_vg_row (win, vg_id, name);

  /* El grupo nuevo toma todas las particiones LVM PV que estaban libres. */
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *pv = g_ptr_array_index (win->rows, i);

      if (pv->kind == ROW_PART && pv->fs == FS_LVM && pv->vg_id == 0)
        pv->vg_id = vg_id;
    }

  msg = g_strdup_printf (T ("Grupo «%s» creado con %u volumen(es) físico(s). "
                         "Usa «Volumen lógico» para repartir su espacio."),
                         name, n_free);

  window_refresh (win);
  window_select_row (win, vg);
  window_toast (win, msg);
}

/* --------------------------------------------------------------------- *
 * Menú contextual de la barra (clic derecho)
 * --------------------------------------------------------------------- */

/* Crea una partición primaria al principio del hueco que hay antes de
 * `owner` (las demás particiones no se mueven). */
static void
window_add_partition_in_gap (PeWindow *win, PartRow *owner)
{
  gint64 size;
  guint from, to;
  GdkRGBA color;
  PartRow *row;

  if (owner == NULL || owner->gap_mib <= 0 ||
      !g_ptr_array_find (win->rows, owner, &to))
    return;

  if (win->table_type == TABLE_MBR && window_n_parts (win) >= MBR_MAX_PARTS)
    {
      window_toast (win, T ("Una tabla MBR admite como máximo 4 particiones primarias. "
                            "Para tener más, deja libre una y crea una partición extendida: "
                            "dentro de ella caben las particiones lógicas que quieras."));
      return;
    }

  window_push_undo (win, NULL, NULL);

  size = MIN (owner->gap_mib, (gint64) 1024);
  color = window_pick_color (win);
  row = window_add_data_row (win, ROW_PART, 0, FS_EXT4, MOUNT_NONE, size, "", &color);

  /* La fila se crea al final: colocarla justo antes de la dueña del hueco */
  if (g_ptr_array_find (win->rows, row, &from))
    {
      g_ptr_array_steal_index (win->rows, from);
      g_ptr_array_find (win->rows, owner, &to);
      g_ptr_array_insert (win->rows, (gint) to, row);
    }

  row->gap_mib = 0;
  owner->gap_mib -= size;

  window_refresh (win);
  window_select_row (win, row);
}

static void
menu_add_primary (GtkButton *button, PeWindow *win)
{
  PartRow *owner = win->menu_gap_owner;

  partition_bar_hide_menu (win->partition_bar);

  if (owner != NULL && g_ptr_array_find (win->rows, owner, NULL))
    window_add_partition_in_gap (win, owner);
  else
    window_add_partition (win, FALSE);
}

/* Con la extendida seleccionada: partición lógica dentro de ella. */
static void
menu_add_logical (GtkButton *button, PeWindow *win)
{
  partition_bar_hide_menu (win->partition_bar);
  window_add_partition (win, TRUE);
}

static void
menu_add_extended (GtkButton *button, PeWindow *win)
{
  partition_bar_hide_menu (win->partition_bar);
  on_add_ext_clicked (NULL, win);
}

/* "Agregar grupo de volúmenes" sobre el espacio libre: crea ahí la partición
 * «LVM PV» que hace de volumen físico y, con ella, el grupo. */
static void
menu_add_vg (GtkButton *button, PeWindow *win)
{
  gint64 free_mib = window_free_mib (win);
  guint undo_before;
  GdkRGBA color;

  partition_bar_hide_menu (win->partition_bar);

  if (window_first_vg (win) != NULL || free_mib <= 0)
    return;

  if (win->table_type == TABLE_MBR && window_n_parts (win) >= MBR_MAX_PARTS)
    {
      window_toast (win, T ("Una tabla MBR admite como máximo 4 particiones primarias. "
                            "Para tener más, deja libre una y crea una partición extendida: "
                            "dentro de ella caben las particiones lógicas que quieras."));
      return;
    }

  window_push_undo (win, NULL, NULL);
  undo_before = win->undo_stack->len;

  color = window_pick_color (win);
  window_add_data_row (win, ROW_PART, 0, FS_LVM, MOUNT_NONE, free_mib, "", &color);

  on_add_vg_clicked (NULL, win);

  /* Partición + grupo cuentan como un único paso de "deshacer" */
  if (win->undo_stack->len > undo_before)
    window_pop_undo (win);
}

/* Con un volumen físico seleccionado: volumen lógico en su grupo. */
static void
menu_add_lv (GtkButton *button, PeWindow *win)
{
  PartRow *sel = window_selected_row (win);
  PartRow *vg = sel != NULL ? window_find_vg (win, sel->vg_id) : NULL;

  partition_bar_hide_menu (win->partition_bar);

  if (vg != NULL)
    on_add_lv_clicked (NULL, vg);
}

static void
menu_delete_row (GtkButton *button, PeWindow *win)
{
  partition_bar_hide_menu (win->partition_bar);
  window_delete_selected (win);
}

static void
menu_delete_vg (GtkButton *button, PeWindow *win)
{
  partition_bar_hide_menu (win->partition_bar);
  window_request_delete_vg (win);
}

static void
menu_append (GtkWidget  *box,
             const char *icon,
             const char *label,
             gboolean    destructive,
             GCallback   callback,
             PeWindow   *win)
{
  GtkWidget *button = gtk_button_new ();
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *text = gtk_label_new (label);

  gtk_label_set_xalign (GTK_LABEL (text), 0.0);
  gtk_box_append (GTK_BOX (content), gtk_image_new_from_icon_name (icon));
  gtk_box_append (GTK_BOX (content), text);
  gtk_button_set_child (GTK_BUTTON (button), content);
  gtk_widget_add_css_class (button, "flat");
  if (destructive)
    gtk_widget_add_css_class (button, "pe-delete-button");

  g_signal_connect (button, "clicked", callback, win);
  gtk_box_append (GTK_BOX (box), button);
}

/* Clic derecho en la barra: solo se ofrecen las acciones disponibles.
 *   - espacio libre: agregar partición / extendida / grupo de volúmenes
 *   - partición extendida: además, agregar una partición lógica dentro
 *   - volumen físico LVM: además, agregar un volumen lógico a su grupo
 *   - partición o volumen: eliminarla y, si pertenece a un grupo, el grupo */
static void
on_bar_context_menu (PartitionBar *bar,
                     int           index,
                     guint         sub_id,
                     gboolean      free_space,
                     double        x,
                     double        y,
                     PeWindow     *win)
{
  GtkWidget *box;
  guint n_items = 0;

  if (win->updating)
    return;

  box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);

  win->menu_gap_owner = NULL;

  if (free_space && win->seg_gap_owner != NULL && index >= 0 &&
      (guint) index < win->seg_gap_owner->len &&
      g_ptr_array_index (win->seg_gap_owner, index) != NULL)
    {
      /* Hueco entre particiones: solo cabe una partición nueva ahí */
      gboolean mbr_full = win->table_type == TABLE_MBR &&
                          window_n_parts (win) >= MBR_MAX_PARTS;

      if (!mbr_full)
        {
          win->menu_gap_owner = g_ptr_array_index (win->seg_gap_owner, index);
          menu_append (box, "list-add-symbolic", T ("Agregar nueva partición"),
                       FALSE, G_CALLBACK (menu_add_primary), win);
          n_items++;
        }
    }
  else if (free_space)
    {
      gboolean is_mbr = win->table_type == TABLE_MBR;
      gboolean mbr_full = is_mbr && window_n_parts (win) >= MBR_MAX_PARTS;
      gboolean has_room = window_free_mib (win) > 0 && !mbr_full;

      if (has_room)
        {
          menu_append (box, "list-add-symbolic", T ("Agregar nueva partición"),
                       FALSE, G_CALLBACK (menu_add_primary), win);
          n_items++;
        }
      if (has_room && is_mbr && window_extended (win) == NULL)
        {
          menu_append (box, "list-add-symbolic", T ("Agregar partición extendida"),
                       FALSE, G_CALLBACK (menu_add_extended), win);
          n_items++;
        }
      if (has_room && window_first_vg (win) == NULL)
        {
          menu_append (box, "list-add-symbolic", T ("Agregar grupo de volúmenes"),
                       FALSE, G_CALLBACK (menu_add_vg), win);
          n_items++;
        }
    }
  else
    {
      PartRow *row = sub_id != 0 ? window_find_by_id (win, sub_id)
                                 : window_seg_part (win, index);

      if (row != NULL)
        {
          /* Las acciones actúan sobre la fila seleccionada */
          window_select_row (win, row);

          /* Partición extendida con sitio: crear una lógica dentro de ella */
          if (row->extended && ext_has_room (win))
            {
              menu_append (box, "list-add-symbolic", T ("Agregar nueva partición"),
                           FALSE, G_CALLBACK (menu_add_logical), win);
              n_items++;
            }

          /* Volumen físico (partición «LVM PV») de un grupo con sitio:
           * crear un volumen lógico en ese grupo */
          if (row->kind == ROW_PART && row->fs == FS_LVM && !row->extended &&
              row->vg_id != 0 && window_find_vg (win, row->vg_id) != NULL &&
              vg_free_mib (win, row->vg_id) > 0)
            {
              menu_append (box, "list-add-symbolic", T ("Agregar volumen lógico"),
                           FALSE, G_CALLBACK (menu_add_lv), win);
              n_items++;
            }

          menu_append (box, "user-trash-symbolic",
                       row->kind == ROW_LV ? T ("Eliminar volumen lógico")
                                           : T ("Eliminar partición"),
                       TRUE, G_CALLBACK (menu_delete_row), win);
          n_items++;

          if (row_selected_vg_id (row) != 0)
            {
              menu_append (box, "user-trash-symbolic", T ("Eliminar grupo de volúmenes"),
                           TRUE, G_CALLBACK (menu_delete_vg), win);
              n_items++;
            }
        }
    }

  if (n_items == 0)
    {
      g_object_ref_sink (box);
      g_object_unref (box);
      return;
    }

  partition_bar_show_menu (bar, box, x, y);
}

static const char *
table_type_name (TableType type)
{
  return type == TABLE_GPT ? "GPT" : "MBR";
}

/* Paso 2: confirmar el borrado de todo. */
static void
on_new_table_response (AdwAlertDialog *dialog, const char *response, PeWindow *win)
{
  TableType type = (TableType) GPOINTER_TO_INT (g_object_get_data (G_OBJECT (dialog),
                                                                    "pe-table-type"));
  g_autofree char *text = NULL;

  if (g_strcmp0 (response, "clear") != 0 || win->rows == NULL)
    return;

  window_push_undo (win, NULL, NULL);
  window_clear_rows (win);
  win->table_type = type;
  window_refresh (win);
  window_sync_selection (win);

  text = g_strdup_printf (T ("Nueva tabla de particiones %s creada."), table_type_name (type));
  window_toast (win, text);
}

static void
window_confirm_new_table (PeWindow *win, TableType type)
{
  AdwAlertDialog *dialog;
  g_autofree char *heading = g_strdup_printf (T ("¿Crear una tabla de particiones %s?"),
                                              table_type_name (type));

  dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (heading,
              T ("Se quitarán todas las particiones y grupos de volúmenes de la lista. "
              "No se escribe nada en el disco hasta que inicies la instalación.")));

  adw_alert_dialog_add_responses (dialog,
                                    "cancel", T ("Cancelar"),
                                    "clear",  T ("Borrar todo"),
                                    NULL);
  adw_alert_dialog_set_response_appearance (dialog, "clear", ADW_RESPONSE_DESTRUCTIVE);
  adw_alert_dialog_set_default_response (dialog, "cancel");
  adw_alert_dialog_set_close_response (dialog, "cancel");

  g_object_set_data (G_OBJECT (dialog), "pe-table-type",
                     GINT_TO_POINTER ((int) type));
  g_signal_connect (dialog, "response", G_CALLBACK (on_new_table_response), win);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (win));
}

/* Paso 1: elegir MBR o GPT. */
static void
on_table_type_response (AdwAlertDialog *dialog, const char *response, PeWindow *win)
{
  if (win->rows == NULL)
    return;

  if (g_strcmp0 (response, "gpt") == 0)
    window_confirm_new_table (win, TABLE_GPT);
  else if (g_strcmp0 (response, "mbr") == 0)
    window_confirm_new_table (win, TABLE_MBR);
}

static GtkWidget *
table_type_info (const char *title, const char *uri, const char *description)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 2);
  GtkWidget *link = gtk_link_button_new_with_label (uri, title);
  GtkWidget *desc = gtk_label_new (description);

  gtk_widget_set_halign (link, GTK_ALIGN_START);
  gtk_widget_add_css_class (desc, "dim-label");
  gtk_label_set_xalign (GTK_LABEL (desc), 0.0);
  gtk_label_set_wrap (GTK_LABEL (desc), TRUE);

  gtk_box_append (GTK_BOX (box), link);
  gtk_box_append (GTK_BOX (box), desc);

  return box;
}

static void
on_new_table_clicked (GtkButton *button, PeWindow *win)
{
  AdwAlertDialog *dialog;
  GtkWidget *extra;
  g_autofree char *body = g_strdup_printf (
              T ("Se usará en el dispositivo %s. En el siguiente paso se te pedirá "
              "confirmar que se borrará todo."), win->disk_path);

  dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (T ("Elige el tipo de tabla de particiones"), body));

  extra = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_box_append (GTK_BOX (extra),
                  table_type_info ("MBR (Master Boot Record)",
                                   "https://wiki.archlinux.org/title/Partitioning#Master_Boot_Record",
                                   T ("Formato clásico para arranque BIOS/Legacy. Hasta 4 "
                                   "particiones primarias y discos de hasta 2 TiB.")));
  gtk_box_append (GTK_BOX (extra),
                  table_type_info ("GPT (GUID Partition Table)",
                                   "https://wiki.archlinux.org/title/Partitioning#GUID_Partition_Table",
                                   T ("Formato moderno, necesario para arranque UEFI. Admite "
                                   "muchas particiones y discos de más de 2 TiB.")));
  {
    /* Por qué solo se puede elegir una de las dos */
    GtkWidget *note = gtk_label_new (
      win->is_uefi
        ? T ("Este equipo arrancó en modo UEFI: la tabla tiene que ser GPT. Para usar "
             "MBR hay que reiniciar el instalador en modo BIOS/Legacy.")
        : T ("Este equipo arrancó en modo BIOS/Legacy: la tabla tiene que ser MBR. Para "
             "usar GPT hay que reiniciar el instalador en modo UEFI, si tu equipo lo admite."));

    gtk_label_set_xalign (GTK_LABEL (note), 0.0);
    gtk_label_set_wrap (GTK_LABEL (note), TRUE);
    gtk_widget_add_css_class (note, "heading");
    gtk_box_append (GTK_BOX (extra), note);
  }

  adw_alert_dialog_set_extra_child (dialog, extra);

  /* Solo se ofrece la tabla con la que este equipo puede arrancar tal como
   * está ahora: la otra dejaría el diseño sin poder instalarse. */
  if (win->is_uefi)
    {
      adw_alert_dialog_add_responses (dialog, "cancel", T ("Cancelar"), "gpt", "GPT", NULL);
      adw_alert_dialog_set_response_appearance (dialog, "gpt", ADW_RESPONSE_SUGGESTED);
      adw_alert_dialog_set_default_response (dialog, "gpt");
    }
  else
    {
      adw_alert_dialog_add_responses (dialog, "cancel", T ("Cancelar"), "mbr", "MBR", NULL);
      adw_alert_dialog_set_response_appearance (dialog, "mbr", ADW_RESPONSE_SUGGESTED);
      adw_alert_dialog_set_default_response (dialog, "mbr");
    }
  adw_alert_dialog_set_close_response (dialog, "cancel");

  g_signal_connect (dialog, "response", G_CALLBACK (on_table_type_response), win);
  adw_dialog_present (ADW_DIALOG (dialog), GTK_WIDGET (win));
}

/* Tecla Supr: elimina la fila seleccionada (salvo que se esté escribiendo). */
static gboolean
on_key_pressed (GtkEventControllerKey *controller,
                guint                  keyval,
                guint                  keycode,
                GdkModifierType        state,
                PeWindow              *win)
{
  GtkWidget *focus;

  /* Ctrl+Z: deshacer el último cambio (salvo que se esté escribiendo). */
  if ((state & GDK_CONTROL_MASK) != 0 &&
      (state & (GDK_ALT_MASK | GDK_SHIFT_MASK | GDK_SUPER_MASK)) == 0 &&
      (keyval == GDK_KEY_z || keyval == GDK_KEY_Z))
    {
      focus = (window_toplevel (win) != NULL ? gtk_window_get_focus (window_toplevel (win)) : NULL);
      if (focus != NULL && GTK_IS_EDITABLE (focus))
        return FALSE;

      window_undo (win);
      return TRUE;
    }

  if (keyval != GDK_KEY_Delete && keyval != GDK_KEY_KP_Delete)
    return FALSE;

  if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK | GDK_SUPER_MASK)) != 0)
    return FALSE;

  focus = (window_toplevel (win) != NULL ? gtk_window_get_focus (window_toplevel (win)) : NULL);
  if (focus != NULL && GTK_IS_EDITABLE (focus))
    return FALSE;

  if (window_selected_row (win) == NULL)
    return FALSE;

  window_delete_selected (win);

  return TRUE;
}

static void
on_undo_clicked (GtkButton *button, PeWindow *win)
{
  window_undo (win);
}

/* --------------------------------------------------------------------- *
 * Validación e integración con el instalador
 * --------------------------------------------------------------------- */

/* TRUE si alguna partición o volumen lógico se monta en «/». */
static gboolean
window_has_root (PeWindow *win)
{
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind != ROW_VG && !row->extended &&
          row->mount != MOUNT_NONE &&
          strcmp (MOUNT_NAMES[row->mount], "/") == 0)
        return TRUE;
    }

  return FALSE;
}

/* Tamaño máximo que puede direccionar una tabla MBR: 2 TiB. */
#define MBR_LIMIT_MIB ((gint64) 2 * 1024 * 1024)

/* ERROR del diseño: motivo por el que todavía no se puede instalar, o NULL.
 * Mientras haya uno, el instalador no deja pulsar «Siguiente». El orden va
 * de lo que invalida todo el disco a lo que afecta a una sola partición. */
static const char *
window_error (PeWindow *win)
{
  const char *problem = window_problem (win);
  gboolean has_root = FALSE, has_efi = FALSE;

  if (problem != NULL)
    return problem;

  /* Modo de arranque y tipo de tabla que no casan: nada de lo que se
   * diseñe sobre esta tabla podría arrancar en este modo. */
  if (win->is_uefi && win->table_type == TABLE_MBR)
    return T ("Este equipo arrancó en modo UEFI, pero el disco usa una tabla MBR "
           "(la de BIOS/Legacy). Elige: crear una tabla GPT con «Nueva tabla de "
           "particiones» (se borra todo el disco), o reiniciar el instalador en "
           "modo BIOS/Legacy para conservar el disco como está.");

  if (!win->is_uefi && win->table_type == TABLE_GPT)
    return T ("Este equipo arrancó en modo BIOS/Legacy, pero el disco usa una tabla "
           "GPT (la de UEFI). Elige: reiniciar el instalador en modo UEFI, si tu "
           "equipo lo admite, para conservar el disco como está, o crear una tabla "
           "MBR con «Nueva tabla de particiones» (se borra todo el disco).");

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG || row->extended || row->mount == MOUNT_NONE)
        continue;

      /* Dos volúmenes no pueden montarse en el mismo directorio */
      for (guint j = i + 1; j < win->rows->len; j++)
        {
          PartRow *other = g_ptr_array_index (win->rows, j);

          if (other->kind != ROW_VG && !other->extended &&
              other->mount == row->mount)
            return T ("Hay dos particiones con el mismo punto de montaje.");
        }

      if (strcmp (MOUNT_NAMES[row->mount], "/") == 0)
        has_root = TRUE;
      if (row->mount == MOUNT_EFI)
        has_efi = TRUE;
    }

  if (!has_root)
    return T ("Falta una partición con el punto de montaje «/» (raíz del sistema).");

  if (win->is_uefi && !has_efi)
    return T ("Este equipo arranca en modo UEFI: falta una partición FAT32 "
           "montada en /boot/efi.");

  /* MBR no puede direccionar más allá de 2 TiB */
  if (win->table_type == TABLE_MBR)
    {
      for (guint i = 0; i < win->rows->len; i++)
        {
          PartRow *row = g_ptr_array_index (win->rows, i);

          if (row->kind == ROW_PART &&
              row_start_mib (row) + row->size_mib > MBR_LIMIT_MIB)
            return T ("Una tabla MBR solo alcanza los primeros 2 TiB del disco y hay "
                   "particiones que pasan de ahí. Redúcelas para que terminen antes "
                   "de los 2 TiB; el resto del disco no se puede usar con MBR.");
        }
    }

  /* Raíz cifrada: los kernels tienen que quedar fuera de ella, porque el
   * gestor de arranque no puede leer un volumen cifrado. Vale una partición
   * /boot o, en UEFI, una partición EFI de 300 MiB o más (el instalador la
   * monta en /boot). Es la misma regla que aplica data/bash/disco/manual.sh. */
  {
    PartRow *vg = window_first_vg (win);
    gboolean root_enc = FALSE, root_lv = FALSE, pv_enc = FALSE, has_boot = FALSE;
    gint64 efi_mib = 0;

    for (guint i = 0; i < win->rows->len; i++)
      {
        PartRow *row = g_ptr_array_index (win->rows, i);
        gboolean enc, is_root;

        if (row->kind == ROW_VG || row->extended)
          continue;

        enc = row_enc_state (row) == ENC_OK;
        is_root = row->mount != MOUNT_NONE &&
                  strcmp (MOUNT_NAMES[row->mount], "/") == 0;

        if (row->kind == ROW_PART)
          {
            if (row->mount == MOUNT_BOOT)
              has_boot = TRUE;
            if (row->mount == MOUNT_EFI)
              efi_mib = row->size_mib;
            if (row->fs == FS_LVM && vg != NULL && row->vg_id == vg->vg_id && enc)
              pv_enc = TRUE;
          }

        if (is_root && enc)
          root_enc = TRUE;
        if (is_root && row->kind == ROW_LV)
          root_lv = TRUE;
      }

    if (root_lv && pv_enc)
      root_enc = TRUE;

    if (root_enc && !has_boot && !(win->is_uefi && efi_mib >= 300))
      return T ("La raíz está cifrada: añade una partición /boot sin cifrar "
             "(unos 1024 MiB) o, en UEFI, una partición EFI de al menos 300 MiB.");
  }

  /* Una partición que se conserva debe tener un sistema que se pueda montar */
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART && row->existing && !row->orig_fs_known &&
          row->mount != MOUNT_NONE && !row_will_format (row))
        return T ("Una partición con punto de montaje tiene un sistema de archivos "
               "que el instalador no puede usar: marca «Formatear» en ella.");
    }

  return NULL;
}

/* AVISO (no impide instalar): el diseño ya no coincide con el disco. */
static const char *
window_notice (PeWindow *win)
{
  if (win->n_existing > 0 && !window_structure_unchanged (win))
    {
      if (window_n_preserved (win) == 0)
        return T ("Has cambiado las particiones del disco: al instalar se BORRARÁ "
                  "TODO el disco y se creará esta tabla. «Deshacer cambio» lo revierte.");

      return T ("Solo se conservan las particiones marcadas «se conserva»; las "
                "nuevas, movidas, reducidas o eliminadas pierden sus datos al instalar.");
    }

  return NULL;
}

/* Texto de la franja superior: el error que impide instalar o, si no hay
 * ninguno, el aviso sobre lo que se va a borrar. NULL si no hay nada que decir. */
static const char *
window_save_problem (PeWindow *win)
{
  const char *error = window_error (win);

  return error != NULL ? error : window_notice (win);
}

static void
on_back_clicked (GtkButton *button, PeWindow *win)
{
  if (win->back_callback != NULL)
    win->back_callback (win, win->back_user_data);
}

/* TRUE si el diseño se puede instalar: no tiene ningún error (los avisos
 * sobre lo que se va a borrar no cuentan). */
gboolean
pe_window_is_valid (PeWindow *win)
{
  g_return_val_if_fail (PE_IS_WINDOW (win), FALSE);

  return win->rows != NULL && window_error (win) == NULL;
}

/* --------------------------------------------------------------------- *
 * Exportación a variables bash
 * --------------------------------------------------------------------- */

static const char *
fs_token (PartRow *row)
{
  static const char *const tokens[] = {
    "ext4", "btrfs", "xfs", "swap", "fat32", "ntfs", "lvm"
  };

  if (row->extended)
    return "none";

  /* Partición existente que se conserva y cuyo sistema el editor no maneja:
   * se exporta su nombre real (o "unknown" si no tiene ninguno). */
  if (row->kind == ROW_PART && row->existing && !row->orig_fs_known &&
      !row_will_format (row))
    return (row->orig_fs_name != NULL && row->orig_fs_name[0] != '\0')
             ? row->orig_fs_name : "unknown";

  return row->fs < G_N_ELEMENTS (tokens) ? tokens[row->fs] : "ext4";
}

static const char *
mount_token (PartRow *row)
{
  if (row->extended || row->mount == MOUNT_NONE)
    return "none";

  return MOUNT_NAMES[row->mount];
}

/* Copia `text` dejando solo caracteres seguros para un campo separado por
 * '|' dentro de una cadena bash. Con `strict`, solo los válidos en un nombre
 * de LVM (letras, dígitos, '_', '.', '+', '-'). */
static char *
clean_field (const char *text, gboolean strict)
{
  GString *out = g_string_new (NULL);

  for (const char *p = text != NULL ? text : ""; *p != '\0'; p++)
    {
      guchar c = (guchar) *p;

      if (strict)
        {
          if (g_ascii_isalnum (c) || c == '_' || c == '.' || c == '+' ||
              (c == '-' && out->len > 0))
            g_string_append_c (out, (char) c);
          else
            g_string_append_c (out, '_');
        }
      else if (c == '|' || c < 0x20)
        g_string_append_c (out, '_');
      else
        g_string_append_c (out, (char) c);
    }

  return g_string_free (out, FALSE);
}

/* Añade `    "valor"\n` escapado para bash. */
static void
append_array_item (GString *out, const char *value)
{
  g_autofree char *escaped = vars_escape_value (value);

  g_string_append_printf (out, "    \"%s\"\n", escaped);
}

static void
append_array (GString *out, const char *name, GString *items)
{
  if (items->len == 0)
    g_string_append_printf (out, "%s=()\n", name);
  else
    g_string_append_printf (out, "%s=(\n%s)\n", name, items->str);
}

char *
pe_window_build_variables (PeWindow *win)
{
  GString *out = g_string_new (NULL);
  GString *parts = g_string_new (NULL), *part_keys = g_string_new (NULL);
  GString *lvs = g_string_new (NULL), *lv_keys = g_string_new (NULL);
  PartRow *vg = window_first_vg (win);
  g_autofree char *vg_name = vg != NULL ? clean_field (vg->vg_name, TRUE) : g_strdup ("");
  gint64 disk_pos = 0;    /* dónde acaba la última partición primaria */
  gint64 ext_start = 0;   /* inicio de la partición extendida */

  g_return_val_if_fail (PE_IS_WINDOW (win), NULL);

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);
      gboolean encrypted = row_enc_state (row) == ENC_OK;
      g_autofree char *label = NULL;
      g_autofree char *entry = NULL;

      if (row->kind == ROW_PART)
        {
          gint64 start_mib;

          /* Inicio en el disco: las primarias van una tras otra con sus
           * huecos; las lógicas, dentro de la extendida. */
          if (row->logical)
            start_mib = ext_start + logical_offset_mib (win, row);
          else
            {
              start_mib = disk_pos + row->gap_mib;
              disk_pos = start_mib + row->size_mib;
              if (row->extended)
                ext_start = start_mib;
            }

          const char *type = row->extended ? "extended"
                           : row->logical  ? "logical" : "primary";
          gboolean in_vg = row->fs == FS_LVM && !row->extended &&
                           vg != NULL && row->vg_id == vg->vg_id;

          label = clean_field (row->extended ? "" : row->label, FALSE);
          g_autofree char *origin = row_preserved (row)
            ? g_strdup_printf ("%d", row->orig_number) : g_strdup ("new");

          entry = g_strdup_printf ("%d|%s|%" G_GINT64_FORMAT "|%s|%s|%s|%s|%s|%s|%" G_GINT64_FORMAT "|%s",
                                   row_device_number (row), type, row->size_mib,
                                   fs_token (row), mount_token (row), label,
                                   encrypted ? "yes" : "no",
                                   in_vg ? vg_name : "",
                                   (row->extended || !row_will_format (row)) ? "no" : "yes",
                                   start_mib, origin);
          append_array_item (parts, entry);
          append_array_item (part_keys, encrypted ? row->password : "");
        }
      else if (row->kind == ROW_LV)
        {
          g_autofree char *raw_name = lv_name (row);
          g_autofree char *name = clean_field (raw_name, TRUE);

          label = clean_field (row->label, FALSE);
          entry = g_strdup_printf ("%s|%" G_GINT64_FORMAT "|%s|%s|%s|%s",
                                   name, row->size_mib, fs_token (row),
                                   mount_token (row), label,
                                   encrypted ? "yes" : "no");
          append_array_item (lvs, entry);
          append_array_item (lv_keys, encrypted ? row->password : "");
        }
    }

  g_string_append_printf (out, "MANUAL_TABLE_TYPE=\"%s\"\n",
                          win->table_type == TABLE_GPT ? "gpt" : "mbr");
  g_string_append_printf (out, "MANUAL_DISK_SIZE_MIB=\"%" G_GINT64_FORMAT "\"\n",
                          win->total_mib);
  g_string_append_printf (out, "MANUAL_REPARTITION=\"%s\"\n",
                          window_structure_unchanged (win) ? "no"
                          : window_n_preserved (win) > 0   ? "partial" : "full");

  /* Particiones del disco que hay que eliminar: las que ya no se conservan */
  {
    GString *deleted = g_string_new (NULL);

    for (guint i = 0; win->orig_numbers != NULL && i < win->orig_numbers->len; i++)
      {
        int number = g_array_index (win->orig_numbers, int, i);
        gboolean kept = FALSE;

        for (guint j = 0; j < win->rows->len && !kept; j++)
          {
            PartRow *row = g_ptr_array_index (win->rows, j);

            kept = row_preserved (row) && row->orig_number == number;
          }

        if (!kept)
          g_string_append_printf (deleted, "%s%d", deleted->len > 0 ? " " : "", number);
      }

    g_string_append_printf (out, "MANUAL_DELETE_PARTITIONS=(%s)\n", deleted->str);
    g_string_free (deleted, TRUE);
  }

  g_string_append (out, "# numero|tipo|tamano_MiB|sistema|montaje|etiqueta|cifrado|grupo_LVM|formatear|inicio_MiB|origen\n");
  append_array (out, "MANUAL_PARTITIONS", parts);
  g_string_append (out, "# Clave de cifrado de cada particion (mismo orden; vacia si no se cifra)\n");
  append_array (out, "MANUAL_PARTITION_KEYS", part_keys);
  g_string_append_printf (out, "MANUAL_VG_NAME=\"%s\"\n", vg_name);
  g_string_append (out, "# nombre|tamano_MiB|sistema|montaje|etiqueta|cifrado\n");
  append_array (out, "MANUAL_LVS", lvs);
  g_string_append (out, "# Clave de cifrado de cada volumen logico (mismo orden)\n");
  append_array (out, "MANUAL_LV_KEYS", lv_keys);

  g_string_free (parts, TRUE);
  g_string_free (part_keys, TRUE);
  g_string_free (lvs, TRUE);
  g_string_free (lv_keys, TRUE);

  return g_string_free (out, FALSE);
}

/* --------------------------------------------------------------------- *
 * Idioma
 * --------------------------------------------------------------------- */

/* Cambia el texto de un botón cuyo hijo es un AdwButtonContent. */
static void
button_set_text (GtkButton *button, const char *label, const char *tooltip)
{
  GtkWidget *child = gtk_button_get_child (button);

  if (ADW_IS_BUTTON_CONTENT (child))
    adw_button_content_set_label (ADW_BUTTON_CONTENT (child), label);
  else
    gtk_button_set_label (button, label);

  if (tooltip != NULL)
    gtk_widget_set_tooltip_text (GTK_WIDGET (button), tooltip);
}

/* Pone en el idioma actual los textos fijos de la plantilla (los de las
 * filas y los avisos se generan al refrescar). */
static void
window_apply_language (PeWindow *win)
{
  for (guint c = 0; c < N_COLS; c++)
    if (win->col_titles[c] != NULL)
      gtk_label_set_text (GTK_LABEL (win->col_titles[c]), T (COL_TITLES[c]));

  if (win->placeholder != NULL)
    gtk_label_set_text (GTK_LABEL (win->placeholder), T ("Sin particiones"));

  gtk_widget_set_tooltip_text (GTK_WIDGET (win->back_button),
                               T ("Regresar a selección del disco"));
  button_set_text (win->new_table_button, T ("Nueva tabla de particiones"), NULL);
  button_set_text (win->undo_button, T ("Deshacer cambio"),
                   T ("Deshace el último cambio (Ctrl+Z)"));
  button_set_text (win->add_button, T ("Agregar nueva partición"), NULL);
  button_set_text (win->add_ext_button, T ("Agregar partición extendida"), NULL);
  button_set_text (win->del_button, T ("Eliminar partición"),
                   T ("Elimina la partición o el volumen lógico seleccionado (tecla Supr)"));
  button_set_text (win->add_vg_button, T ("Agregar grupo de volúmenes"), NULL);
  button_set_text (win->del_vg_button, T ("Eliminar grupo de volúmenes"),
                   T ("Elimina el grupo de volúmenes de la fila seleccionada y "
                      "todos sus volúmenes lógicos"));

  if (win->disk_path != NULL)
    {
      g_autofree char *title = g_strdup_printf (T ("Disco %s"), win->disk_path);

      gtk_label_set_text (win->disk_title_label, title);
    }
}

/* El idioma de la aplicación cambió: retraduce la plantilla y reconstruye
 * las filas (sus desplegables y textos se crean ya traducidos). El diseño,
 * la selección y el historial de "deshacer" se conservan. */
void
pe_window_update_language (PeWindow *win)
{
  Snapshot *snap;

  g_return_if_fail (PE_IS_WINDOW (win));

  if (win->rows == NULL)
    return;

  window_apply_language (win);

  snap = snapshot_take (win);
  window_restore (win, snap);
  snapshot_free (snap);
}

/* --------------------------------------------------------------------- *
 * GObject
 * --------------------------------------------------------------------- */

static void
pe_window_dispose (GObject *object)
{
  PeWindow *self = PE_WINDOW (object);

  self->updating++;

  /* Soltar primero el hijo del AdwBin: si la plantilla lo destruye antes,
   * el AdwBin se queda con un puntero colgante y falla al liberarlo. */
  adw_bin_set_child (ADW_BIN (self), NULL);
  gtk_widget_dispose_template (GTK_WIDGET (self), PE_TYPE_WINDOW);

  g_clear_pointer (&self->rows, g_ptr_array_unref);
  g_clear_pointer (&self->undo_stack, g_ptr_array_unref);
  g_clear_pointer (&self->drag_snapshot, snapshot_free);
  g_clear_pointer (&self->orig_numbers, g_array_unref);
  g_clear_pointer (&self->seg_rows, g_ptr_array_unref);
  g_clear_pointer (&self->seg_gap_owner, g_ptr_array_unref);
  g_clear_pointer (&self->disk_path, g_free);
  for (guint c = 0; c < N_COLS; c++)
    g_clear_object (&self->col_groups[c]);

  G_OBJECT_CLASS (pe_window_parent_class)->dispose (object);
}

static void
pe_window_class_init (PeWindowClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = pe_window_dispose;

  /* El widget custom tiene que estar registrado antes de cargar la
   * plantilla, ya que el .ui lo referencia como <object class="PartitionBar">. */
  g_type_ensure (PARTITION_TYPE_BAR);

  gtk_widget_class_set_template_from_resource (widget_class,
      "/org/gtk/arcris/partition_editor.ui");

  gtk_widget_class_bind_template_child (widget_class, PeWindow, back_button);

  gtk_widget_class_bind_template_child (widget_class, PeWindow, toast_overlay);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, banner);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, disk_title_label);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, table_label);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, undo_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, new_table_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, add_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, add_ext_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, del_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, add_vg_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, del_vg_button);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, partition_bar);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, legend_box);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, header_box);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, list_box);
}

static void
pe_window_init (PeWindow *self)
{
  GtkWidget *placeholder;

  gtk_widget_init_template (GTK_WIDGET (self));

  self->rows = g_ptr_array_new_with_free_func (part_row_free);
  self->undo_stack = g_ptr_array_new_with_free_func (snapshot_free);
  self->next_seq = 1;
  self->next_vg_id = 1;

  /* Un GtkSizeGroup por columna mantiene alineadas la cabecera y las filas. */
  for (guint c = 0; c < N_COLS; c++)
    {
      GtkWidget *title = gtk_label_new (T (COL_TITLES[c]));

      self->col_titles[c] = title;

      self->col_groups[c] = gtk_size_group_new (GTK_SIZE_GROUP_HORIZONTAL);
      gtk_label_set_xalign (GTK_LABEL (title), 0.0);
      setup_cell (self, c, title);
      if (c == COL_NAME)
        gtk_widget_set_margin_start (title, 6 + 16 + 6); /* asa + espacio */
      gtk_box_append (self->header_box, title);
    }

  placeholder = gtk_label_new (T ("Sin particiones"));
  self->placeholder = placeholder;
  gtk_widget_add_css_class (placeholder, "dim-label");
  gtk_widget_set_margin_top (placeholder, 24);
  gtk_widget_set_margin_bottom (placeholder, 24);
  gtk_list_box_set_placeholder (self->list_box, placeholder);

  gtk_list_box_set_sort_func (self->list_box, list_sort_func, NULL, NULL);

  g_signal_connect (self->list_box, "row-selected",
                    G_CALLBACK (on_row_selected), self);
  g_signal_connect (self->partition_bar, "selection-changed",
                    G_CALLBACK (on_bar_selection_changed), self);
  g_signal_connect (self->partition_bar, "segment-resized",
                    G_CALLBACK (on_bar_segment_resized), self);
  g_signal_connect (self->partition_bar, "segment-left-resized",
                    G_CALLBACK (on_bar_segment_left_resized), self);
  g_signal_connect (self->partition_bar, "sub-selected",
                    G_CALLBACK (on_bar_sub_selected), self);
  g_signal_connect (self->partition_bar, "sub-resized",
                    G_CALLBACK (on_bar_sub_resized), self);
  g_signal_connect (self->partition_bar, "resize-started",
                    G_CALLBACK (on_bar_resize_started), self);
  g_signal_connect (self->partition_bar, "context-menu",
                    G_CALLBACK (on_bar_context_menu), self);
  g_signal_connect (self->add_button, "clicked",
                    G_CALLBACK (on_add_clicked), self);
  g_signal_connect (self->add_ext_button, "clicked",
                    G_CALLBACK (on_add_ext_clicked), self);
  g_signal_connect (self->del_button, "clicked",
                    G_CALLBACK (on_del_clicked), self);
  g_signal_connect (self->add_vg_button, "clicked",
                    G_CALLBACK (on_add_vg_clicked), self);
  g_signal_connect (self->del_vg_button, "clicked",
                    G_CALLBACK (on_del_vg_clicked), self);
  g_signal_connect (self->new_table_button, "clicked",
                    G_CALLBACK (on_new_table_clicked), self);
  g_signal_connect (self->undo_button, "clicked",
                    G_CALLBACK (on_undo_clicked), self);
  g_signal_connect (self->back_button, "clicked",
                    G_CALLBACK (on_back_clicked), self);

  /* Tecla Supr en cualquier parte de la ventana (si no se está escribiendo). */
  {
    GtkEventController *keys = gtk_event_controller_key_new ();

    g_signal_connect (keys, "key-pressed", G_CALLBACK (on_key_pressed), self);
    gtk_widget_add_controller (GTK_WIDGET (self), keys);
  }

  /* El diseño inicial lo carga pe_window_new(), cuando ya se conoce el disco. */
}

/* Carga la hoja de estilos del editor una sola vez por proceso. */
static void
ensure_css_loaded (void)
{
  static gboolean loaded = FALSE;
  GtkCssProvider *provider;
  GdkDisplay *display = gdk_display_get_default ();

  if (loaded || display == NULL)
    return;

  provider = gtk_css_provider_new ();
  gtk_css_provider_load_from_resource (provider, "/org/gtk/arcris/partition_editor.css");
  gtk_style_context_add_provider_for_display (display,
                                              GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref (provider);
  loaded = TRUE;
}

PeWindow *
pe_window_new (const char *disk_path,
               gint64      total_mib,
               gboolean    is_uefi)
{
  PeWindow *win;
  g_return_val_if_fail (disk_path != NULL && total_mib > 0, NULL);

  ensure_css_loaded ();

  win = g_object_new (PE_TYPE_WINDOW, NULL);
  win->disk_path = g_strdup (disk_path);
  win->total_mib = total_mib;
  win->is_uefi   = is_uefi;

  /* Textos de la plantilla en el idioma actual (incluye "Disco /dev/...") */
  window_apply_language (win);

  window_load_initial (win);

  return win;
}

void
pe_window_set_changed_callback (PeWindow     *win,
                                PeWindowFunc  callback,
                                gpointer      user_data)
{
  g_return_if_fail (PE_IS_WINDOW (win));

  win->changed_callback  = callback;
  win->changed_user_data = user_data;
}

void
pe_window_set_back_callback (PeWindow     *win,
                             PeWindowFunc  callback,
                             gpointer      user_data)
{
  g_return_if_fail (PE_IS_WINDOW (win));

  win->back_callback  = callback;
  win->back_user_data = user_data;
}

gboolean
pe_window_has_root (PeWindow *win)
{
  g_return_val_if_fail (PE_IS_WINDOW (win), FALSE);

  return win->rows != NULL && window_has_root (win);
}

/* Sustituye la propuesta inicial por las particiones que ya hay en el disco.
 * `parts` debe venir en el orden en que ocupan el disco (la extendida antes
 * que sus lógicas). Con n_parts == 0 no hace nada (se queda la propuesta). */
void
pe_window_load_existing (PeWindow             *win,
                         gboolean              is_gpt,
                         const PeExistingPart *parts,
                         guint                 n_parts)
{
  gint64 used = 0;       /* espacio ocupado en el diseño (huecos + tamaños) */
  gint64 real_end = 0;   /* dónde acaba de verdad la partición anterior     */

  g_return_if_fail (PE_IS_WINDOW (win));

  if (parts == NULL || n_parts == 0)
    return;

  window_clear_rows (win);
  win->table_type = is_gpt ? TABLE_GPT : TABLE_MBR;
  win->orig_table_type = win->table_type;
  win->n_existing = n_parts;

  g_clear_pointer (&win->orig_numbers, g_array_unref);
  win->orig_numbers = g_array_new (FALSE, FALSE, sizeof (int));
  for (guint i = 0; i < n_parts; i++)
    g_array_append_val (win->orig_numbers, parts[i].number);

  for (guint i = 0; i < n_parts; i++)
    {
      const PeExistingPart *part = &parts[i];
      const char *fs_name = part->fs != NULL ? part->fs : "";
      gboolean known = TRUE;
      guint fs = FS_EXT4;
      gint64 mib = MAX (part->size_mib, (gint64) 1);
      GdkRGBA color;
      PartRow *row;

      if (g_strcmp0 (fs_name, "ext4") == 0)             fs = FS_EXT4;
      else if (g_strcmp0 (fs_name, "btrfs") == 0)       fs = FS_BTRFS;
      else if (g_strcmp0 (fs_name, "xfs") == 0)         fs = FS_XFS;
      else if (g_strcmp0 (fs_name, "swap") == 0)        fs = FS_SWAP;
      else if (g_strcmp0 (fs_name, "vfat") == 0)        fs = FS_FAT32;
      else if (g_strcmp0 (fs_name, "ntfs") == 0)        fs = FS_NTFS;
      else if (g_strcmp0 (fs_name, "LVM2_member") == 0) fs = FS_LVM;
      else                                              known = FALSE;

      gint64 gap = 0;

      /* Las lógicas viven dentro de la extendida: no consumen disco aparte */
      if (!part->logical)
        {
          /* Hueco real antes de la partición. Los de 1 MiB o menos son solo
           * la alineación del principio del disco: no se muestran. */
          gap = part->start_mib - real_end;
          if (gap < 2)
            gap = 0;
          real_end = part->start_mib + part->size_mib;
          if (used + gap + mib > win->total_mib)
            {
              gap = MAX (win->total_mib - used - mib, (gint64) 0);
              mib = MAX (MIN (mib, win->total_mib - used - gap), (gint64) 1);
            }
          used += gap + mib;
        }

      color = window_pick_color (win);
      row = window_add_data_row (win, ROW_PART, 0, fs, MOUNT_NONE, mib,
                                 part->extended ? "" : part->label, &color);

      /* Un volumen físico LVM no lleva etiqueta en el editor */
      if (fs == FS_LVM)
        {
          g_free (row->label);
          row->label = g_strdup ("");
        }

      row->extended      = part->extended;
      row->logical       = part->logical;
      row->gap_mib       = gap;
      row->orig_gap_mib  = gap;
      row->existing      = TRUE;
      row->orig_index    = i;
      row->orig_number   = part->number;
      row->orig_size_mib = mib;
      row->orig_fs       = fs;
      row->orig_fs_known = known && !part->extended;
      row->orig_fs_name  = g_strdup (fs_name);
      row->orig_extended = part->extended;
      row->orig_logical  = part->logical;
      row->format        = FALSE;
    }

  /* Posición de partida de cada una (con todas ya colocadas) */
  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_PART)
        row->orig_start_mib = row_start_mib (row);
    }

  /* Punto de partida limpio: nada que deshacer todavía */
  g_ptr_array_set_size (win->undo_stack, 0);
  win->undo_key = NULL;
  win->undo_owner = NULL;

  window_refresh (win);
  window_sync_selection (win);
}
