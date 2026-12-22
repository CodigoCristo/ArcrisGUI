#include "pe-window.h"
#include "pe-partition-bar.h"

#include <string.h>

/*
 * Simulación en memoria de un editor de particiones sobre un disco de
 * 30 GiB. NO se accede a ningún dispositivo real: todo vive en la lista
 * de filas (PartRow) de la ventana.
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

#define TOTAL_MIB ((gint64) 30 * 1024)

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

typedef struct
{
  const char *fs;
  const char *mount;
  gint64      mib;
} InitialPart;

static const InitialPart INITIAL[] = {
  { "FAT32", "/boot/efi",  1024 },
  { "SWAP",  "",           2048 },
  { "ext4",  "/",         20480 },
  { "ext4",  "/home",      7168 },
};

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
  AdwApplicationWindow parent_instance;

  /* template children */
  AdwToastOverlay *toast_overlay;
  AdwBanner     *banner;
  GtkDropDown   *device_dropdown;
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

G_DEFINE_FINAL_TYPE (PeWindow, pe_window, ADW_TYPE_APPLICATION_WINDOW)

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
        used += row->size_mib;
    }

  return used;
}

/* Espacio libre dentro de la partición extendida (0 si no hay). */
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
        break;
      if (other->logical)
        start += other->size_mib;
    }

  return start;
}

/* Número de partición como en Linux: primarias 1-4, lógicas desde la 5. */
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
        used += row->size_mib;
    }

  return TOTAL_MIB - used;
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

/* Límites de tamaño de una fila:
 *  - partición: crece con el espacio libre del disco; si es un volumen
 *    físico en uso, no puede quedar por debajo de lo que ocupan los LV.
 *  - volumen lógico: crece con el espacio libre de su grupo. */
static gint64
row_max_mib (PartRow *row)
{
  if (row->kind == ROW_LV)
    return row->size_mib + vg_free_mib (row->win, row->vg_id);

  if (row->logical)
    return row->size_mib + ext_free_mib (row->win);

  return row->size_mib + window_free_mib (row->win);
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
    return g_strdup ("Extendida");

  if (row->label != NULL && row->label[0] != '\0')
    return g_strdup (row->label);
  if (row->fs == FS_LVM)
    {
      PartRow *vg = window_find_vg (row->win, row->vg_id);

      if (vg != NULL)
        return g_strdup_printf ("LVM · %s", vg->vg_name);
      return g_strdup ("Volumen físico LVM");
    }
  if (row->fs == FS_SWAP)
    return g_strdup ("SWAP");
  if (row->mount == MOUNT_EFI)
    return g_strdup ("Sistema EFI");
  if (strcmp (mount, "/") == 0)
    return g_strdup ("Raíz");
  if (strcmp (mount, "/home") == 0)
    return g_strdup ("Datos de usuario");
  if (row->mount != MOUNT_NONE)
    return g_strdup (mount);

  return g_strdup_printf ("Partición %u", index + 1);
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

  if (row->logical)
    return g_strdup_printf ("↳ vda%d", row_part_number (row));

  return g_strdup_printf ("vda%d", row_part_number (row));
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
      msg = "En esta simulación, LVM PV solo se admite en particiones primarias.";
    }

  /* SWAP y volúmenes físicos LVM no se montan ni llevan etiqueta de montaje. */
  if ((row->fs == FS_SWAP || row->fs == FS_LVM) && row->mount != MOUNT_NONE)
    {
      row->mount = MOUNT_NONE;
      msg = "SWAP y LVM PV no se montan en un directorio.";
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
      msg = "FAT32 y NTFS no pueden usarse como sistema de Linux; "
            "solo FAT32 en /boot/efi.";
    }

  /* /boot/efi exige FAT32. */
  if (row->mount == MOUNT_EFI && row->fs != FS_FAT32)
    {
      row->mount = MOUNT_NONE;
      msg = "/boot/efi requiere FAT32.";
    }

  /* /boot y /boot/efi se leen antes de pedir la clave: sin cifrado. */
  if ((row->mount == MOUNT_BOOT || row->mount == MOUNT_EFI) && row->encrypted)
    {
      row->encrypted = FALSE;
      row_set_secret (&row->password, "");
      row_set_secret (&row->confirm, "");
      msg = "/boot y /boot/efi no se pueden cifrar; se desactivó el cifrado.";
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
  guint n = 0, max = window_n_logicals (win);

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
  gint64 free_mib = window_free_mib (win);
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
                           create_legend_item ("Espacio libre", size, &FREE_COLOR));
    }
}

/* --------------------------------------------------------------------- *
 * Barra
 * --------------------------------------------------------------------- */

static void
window_rebuild_bar (PeWindow *win)
{
  gint64 free_mib = window_free_mib (win);
  guint n = window_n_parts (win);
  guint total = n + (free_mib > 0 ? 1 : 0);
  PartitionSegment *segs;

  if (total == 0)
    {
      partition_bar_set_segments (win->partition_bar, NULL, 0);
      return;
    }

  segs = g_new0 (PartitionSegment, total);

  for (guint i = 0; i < n; i++)
    {
      PartRow *row = window_nth_part (win, (int) i);

      segs[i].name       = row_display_name (row, i);
      segs[i].fraction   = (double) row->size_mib / (double) TOTAL_MIB;
      segs[i].color      = row->color;
      segs[i].free_space = FALSE;
      segs[i].n_subs     = row->extended
        ? row_build_ext_subs (row, &segs[i].sub_fractions,
                              &segs[i].sub_colors,
                              &segs[i].sub_ids,
                              &segs[i].sub_resizable)
        : row_build_subs (row, &segs[i].sub_fractions,
                          &segs[i].sub_colors,
                          &segs[i].sub_ids,
                          &segs[i].sub_resizable);
    }

  if (free_mib > 0)
    {
      segs[n].name       = g_strdup ("Espacio libre");
      segs[n].fraction   = (double) free_mib / (double) TOTAL_MIB;
      segs[n].color      = FREE_COLOR;
      segs[n].free_space = TRUE;
    }

  partition_bar_set_segments (win->partition_bar, segs, total);

  for (guint i = 0; i < total; i++)
    {
      g_free (segs[i].name);
      g_free (segs[i].sub_fractions);
      g_free (segs[i].sub_colors);
      g_free (segs[i].sub_ids);
      g_free (segs[i].sub_resizable);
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
    case ENC_OK:  return "Cifrado";
    case ENC_BAD: return "Clave inválida";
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
    fs_text = g_strdup ("Extendida");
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
                               can_encrypt ? "Configurar cifrado (LUKS)"
                                           : "/boot y /boot/efi no se pueden cifrar");

  if (state == ENC_OFF)
    {
      status = "Este volumen no estará cifrado.";
      icon = "changes-allow-symbolic";
    }
  else if (state == ENC_OK)
    {
      status = "Las contraseñas coinciden.";
      icon = "changes-prevent-symbolic";
    }
  else if (row->password[0] == '\0')
    {
      status = "Escribe una contraseña para continuar.";
      icon = "dialog-warning-symbolic";
    }
  else if (row->confirm[0] == '\0')
    {
      status = "Repite la contraseña para confirmarla.";
      icon = "dialog-warning-symbolic";
    }
  else
    {
      status = "Las contraseñas no coinciden: la clave no es válida.";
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
                                   "La partición extendida es solo un contenedor");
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
  g_autofree char *pv_text = g_strdup_printf ("Volúmenes físicos (%u)", n_pv);
  g_autofree char *info = NULL;

  if (g_strcmp0 (gtk_editable_get_text (GTK_EDITABLE (vg->vg_entry)), vg->vg_name) != 0)
    gtk_editable_set_text (GTK_EDITABLE (vg->vg_entry), vg->vg_name);

  if (vg_name_conflict (win, vg))
    gtk_widget_add_css_class (vg->vg_entry, "error");
  else
    gtk_widget_remove_css_class (vg->vg_entry, "error");

  gtk_menu_button_set_label (GTK_MENU_BUTTON (vg->vg_pv_button), pv_text);

  if (n_pv == 0)
    info = g_strdup ("Sin volúmenes físicos: márcalos en «Volúmenes físicos».");
  else
    {
      g_autofree char *s_cap  = format_size (cap);
      g_autofree char *s_used = format_size (used);
      g_autofree char *s_free = format_size (cap - used);

      info = g_strdup_printf ("Capacidad %s · En uso %s · Libre %s",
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
        return "Hay volúmenes cifrados con una clave inválida "
               "(vacía o que no coincide con su confirmación).";
    }

  for (guint i = 0; i < win->rows->len; i++)
    {
      PartRow *row = g_ptr_array_index (win->rows, i);

      if (row->kind == ROW_VG && vg_name_conflict (win, row))
        return "Un grupo de volúmenes no tiene nombre o su nombre está repetido.";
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
  if (in_ext)
    {
      can_add = ext_free_mib (win) > 0;
      add_tip = can_add ? "Crea una partición lógica dentro de la extendida"
                        : "La partición extendida no tiene espacio libre";
    }
  else
    {
      can_add = window_free_mib (win) > 0 && !mbr_full;
      if (mbr_full)
        add_tip = "Una tabla MBR admite como máximo 4 particiones primarias "
                  "(la extendida cuenta como una)";
      else if (ext != NULL)
        add_tip = "Crea una partición primaria en el espacio libre del disco. "
                  "Para crear una lógica, selecciona antes la extendida";
      else
        add_tip = "Crea una partición en el espacio libre del disco";
    }

  gtk_widget_set_sensitive (GTK_WIDGET (win->add_button), can_add);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_button), add_tip);

  /* "Agregar partición extendida": solo existe en tablas MBR. */
  can_ext = is_mbr && ext == NULL && window_free_mib (win) > 0 && !mbr_full;
  if (ext != NULL)
    ext_tip = "Ya existe una partición extendida (solo se permite una)";
  else if (mbr_full)
    ext_tip = "Una tabla MBR admite como máximo 4 particiones primarias";
  else if (window_free_mib (win) <= 0)
    ext_tip = "No hay espacio libre en el disco";
  else
    ext_tip = "Crea una partición extendida con todo el espacio libre; "
              "dentro caben las particiones lógicas";

  gtk_widget_set_visible (GTK_WIDGET (win->add_ext_button), is_mbr);
  gtk_widget_set_sensitive (GTK_WIDGET (win->add_ext_button), can_ext);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_ext_button), ext_tip);

  gtk_widget_set_sensitive (GTK_WIDGET (win->del_button),
                            sel != NULL && sel->kind != ROW_VG);

  /* Un solo grupo de volúmenes: con uno creado, el botón se desactiva. */
  gtk_widget_set_sensitive (GTK_WIDGET (win->add_vg_button), !has_vg);
  gtk_widget_set_tooltip_text (GTK_WIDGET (win->add_vg_button),
                               has_vg ? "Ya hay un grupo de volúmenes; elimínalo para crear otro"
                                      : "Crea un grupo de volúmenes LVM con las particiones «LVM PV» libres");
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

  gtk_label_set_text (win->table_label,
                      win->table_type == TABLE_GPT ? "Tabla: GPT" : "Tabla: MBR");

  window_rebuild_bar (win);
  window_rebuild_legend (win);
  window_update_actions (win);

  problem = window_problem (win);
  if (problem != NULL)
    adw_banner_set_title (win->banner, problem);
  adw_banner_set_revealed (win->banner, problem != NULL);

  win->updating--;
}

/* Alterna vista/edición según la fila seleccionada y avisa a la barra. */
static void
window_sync_selection (PeWindow *win)
{
  PartRow *selrow = window_selected_row (win);
  int index = (selrow != NULL && selrow->kind == ROW_PART)
              ? window_part_index (win, selrow) : -1;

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
          window_toast (win, "Este volumen físico está en uso por volúmenes "
                             "lógicos; elimínalos o agrega otro volumen físico.");
          window_pop_undo (win); /* no hubo cambio */
          window_refresh (win); /* devuelve el desplegable a su valor */
          return;
        }

      row->vg_id = 0;
      window_toast (win, "La partición salió del grupo de volúmenes.");
    }

  row->fs = new_fs;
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
          g_autofree char *text = g_strdup_printf ("Volumen físico agregado al grupo «%s».",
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
      window_toast (win, "/boot/efi solo se usa con una tabla GPT (UEFI).");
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

  title = gtk_label_new ("Cifrado de disco (LUKS)");
  gtk_widget_add_css_class (title, "heading");
  gtk_label_set_xalign (GTK_LABEL (title), 0.0);
  gtk_box_append (GTK_BOX (box), title);

  switch_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  switch_label = gtk_label_new ("Cifrar este volumen");
  gtk_label_set_xalign (GTK_LABEL (switch_label), 0.0);
  gtk_widget_set_hexpand (switch_label, TRUE);
  row->enc_switch = gtk_switch_new ();
  gtk_widget_set_valign (row->enc_switch, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (switch_row), switch_label);
  gtk_box_append (GTK_BOX (switch_row), row->enc_switch);
  gtk_box_append (GTK_BOX (box), switch_row);

  l1 = gtk_label_new ("Contraseña");
  gtk_widget_add_css_class (l1, "caption");
  gtk_label_set_xalign (GTK_LABEL (l1), 0.0);
  row->pw_entry = gtk_password_entry_new ();
  gtk_password_entry_set_show_peek_icon (GTK_PASSWORD_ENTRY (row->pw_entry), TRUE);

  l2 = gtk_label_new ("Confirmar contraseña");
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
        text = g_strdup_printf ("Partición extendida eliminada junto con sus %u particiones lógicas.", n);
      else
        text = g_strdup ("Partición extendida eliminada.");
      window_toast (win, text);
      return;
    }

  if (row->kind == ROW_PART && row->fs == FS_LVM && row->vg_id != 0 &&
      vg_used_mib (win, row->vg_id) >
      vg_capacity_mib (win, row->vg_id) - row->size_mib)
    {
      window_toast (win, "Ese volumen físico lo usan volúmenes lógicos: "
                         "elimínalos o agrega otro volumen físico antes.");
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
on_delete_vg_response (AdwMessageDialog *dialog, const char *response, VgDeleteData *d)
{
  PeWindow *win = d->win;

  if (g_strcmp0 (response, "delete") != 0 || win->rows == NULL)
    return;

  window_push_undo (win, NULL, NULL);
  window_delete_vg (win, d->vg_id);
  window_refresh (win);
  window_select_last_part (win);
  window_toast (win, "Grupo de volúmenes eliminado.");
}

static void
window_request_delete_vg (PeWindow *win)
{
  guint vg_id = row_selected_vg_id (window_selected_row (win));
  PartRow *vg = window_find_vg (win, vg_id);
  guint n_lv;
  VgDeleteData *d;
  AdwMessageDialog *dialog;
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
      window_toast (win, "Grupo de volúmenes eliminado.");
      return;
    }

  heading = g_strdup_printf ("¿Eliminar el grupo de volúmenes «%s»?", vg->vg_name);
  body = g_strdup_printf ("Se eliminarán también sus %u volúmenes lógicos. "
                          "Las particiones LVM PV se conservan y quedan libres. "
                          "Es una simulación: no se escribe nada en el disco.",
                          n_lv);

  dialog = ADW_MESSAGE_DIALOG (adw_message_dialog_new (GTK_WINDOW (win), heading, body));
  adw_message_dialog_add_responses (dialog,
                                    "cancel", "Cancelar",
                                    "delete", "Eliminar",
                                    NULL);
  adw_message_dialog_set_response_appearance (dialog, "delete", ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response (dialog, "cancel");
  adw_message_dialog_set_close_response (dialog, "cancel");

  d = g_new0 (VgDeleteData, 1);
  d->win = g_object_ref (win);
  d->vg_id = vg_id;
  g_signal_connect_data (dialog, "response", G_CALLBACK (on_delete_vg_response),
                         d, vg_delete_data_free, 0);
  gtk_window_present (GTK_WINDOW (dialog));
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
      gtk_widget_set_tooltip_text (handle, "Arrastra para cambiar el orden");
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
  row->stacks[COL_FS] = make_cell (win, COL_FS, row->fs_view, row->fs_drop);
  gtk_box_append (GTK_BOX (box), row->stacks[COL_FS]);

  /* Punto de montaje (un LV no puede ir en /boot ni /boot/efi) */
  row->mount_view = new_view_label ();
  row->mount_drop = gtk_drop_down_new_from_strings (is_lv ? LV_MOUNT_NAMES : MOUNT_NAMES);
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
          window_toast (win, "No se puede quitar: los volúmenes lógicos "
                             "ocupan ese espacio.");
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

  child = gtk_label_new ("Marca las particiones «LVM PV» que forman este grupo.");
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
      text = g_strdup_printf ("vda%d · %s", window_part_index (win, pv) + 1, size);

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
      child = gtk_label_new ("No hay volúmenes físicos libres. Crea una "
                             "partición con sistema de archivos «LVM PV».");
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
      window_toast (win, "El grupo no tiene espacio libre: agrega un volumen "
                         "físico o reduce otro volumen lógico.");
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

  title = gtk_label_new ("Grupo de volúmenes");
  gtk_widget_add_css_class (title, "heading");
  gtk_box_append (GTK_BOX (box), title);

  row->vg_entry = gtk_entry_new ();
  gtk_entry_set_max_length (GTK_ENTRY (row->vg_entry), 16);
  gtk_editable_set_width_chars (GTK_EDITABLE (row->vg_entry), 12);
  gtk_widget_set_tooltip_text (row->vg_entry, "Nombre del grupo (letras, números y + _ . -)");
  gtk_box_append (GTK_BOX (box), row->vg_entry);

  /* Volúmenes físicos: popover con una casilla por cada partición LVM PV. */
  row->vg_pv_button = gtk_menu_button_new ();
  gtk_menu_button_set_label (GTK_MENU_BUTTON (row->vg_pv_button), "Volúmenes físicos");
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
  adw_button_content_set_label (ADW_BUTTON_CONTENT (content), "Volumen lógico");
  gtk_button_set_child (GTK_BUTTON (row->vg_add_lv), content);
  gtk_widget_set_tooltip_text (row->vg_add_lv,
                               "Agrega un volumen lógico con el espacio libre del grupo");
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

static void
window_load_initial (PeWindow *win)
{
  window_clear_rows (win);
  win->table_type = TABLE_GPT;

  for (guint i = 0; i < G_N_ELEMENTS (INITIAL); i++)
    {
      guint fs    = index_of (FS_NAMES, INITIAL[i].fs);
      guint mount = index_of (MOUNT_NAMES, INITIAL[i].mount);

      window_add_data_row (win, ROW_PART, 0, fs, mount, INITIAL[i].mib,
                           auto_label (fs, mount),
                           &PALETTE[i % G_N_ELEMENTS (PALETTE)]);
    }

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
      window_toast (win, "No hay cambios que deshacer.");
      return;
    }

  snap = g_ptr_array_steal_index (win->undo_stack, win->undo_stack->len - 1);
  win->undo_key = NULL;
  win->undo_owner = NULL;

  window_restore (win, snap);
  snapshot_free (snap);

  window_toast (win, "Último cambio deshecho.");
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

  row = index >= 0 ? window_nth_part (win, index) : NULL;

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

  row = window_nth_part (win, index);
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

  pv = window_nth_part (win, index);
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

      max_mib = lv->size_mib + ext_free_mib (win);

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
static void
on_add_clicked (GtkButton *button, PeWindow *win)
{
  PartRow *sel = window_selected_row (win);
  PartRow *ext = window_extended (win);
  gboolean logical = ext != NULL && sel != NULL && (sel == ext || sel->logical);
  gint64 free_mib = logical ? ext_free_mib (win) : window_free_mib (win);
  GdkRGBA color;
  PartRow *row;

  if (free_mib <= 0)
    {
      if (logical)
        window_toast (win, "La partición extendida no tiene espacio libre: "
                           "agrándala o reduce una partición lógica.");
      return;
    }

  if (!logical && win->table_type == TABLE_MBR &&
      window_n_parts (win) >= MBR_MAX_PARTS)
    {
      window_toast (win, "Una tabla MBR admite como máximo 4 particiones primarias.");
      return;
    }

  window_push_undo (win, NULL, NULL);

  color = window_pick_color (win);
  row = window_add_data_row (win, ROW_PART, 0, FS_EXT4, MOUNT_NONE,
                             MIN (free_mib, (gint64) 1024), "", &color);

  if (logical)
    {
      row->logical = TRUE;
      window_place_logical (win, row);
    }

  window_refresh (win);
  window_select_row (win, row);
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
      window_toast (win, "Una tabla MBR admite como máximo 4 particiones primarias.");
      return;
    }

  window_push_undo (win, NULL, NULL);

  color = window_pick_color (win);
  row = window_add_data_row (win, ROW_PART, 0, FS_EXT4, MOUNT_NONE,
                             free_mib, "", &color);
  row->extended = TRUE;

  window_refresh (win);
  window_select_row (win, row);
  window_toast (win, "Partición extendida creada. Con ella seleccionada, "
                     "«Agregar nueva partición» crea particiones lógicas.");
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
      window_toast (win, "Primero crea una partición con el sistema de archivos "
                         "«LVM PV»: será el volumen físico del grupo.");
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

  msg = g_strdup_printf ("Grupo «%s» creado con %u volumen(es) físico(s). "
                         "Usa «Volumen lógico» para repartir su espacio.",
                         name, n_free);

  window_refresh (win);
  window_select_row (win, vg);
  window_toast (win, msg);
}

static const char *
table_type_name (TableType type)
{
  return type == TABLE_GPT ? "GPT" : "MBR";
}

/* Paso 2: confirmar el borrado de todo. */
static void
on_new_table_response (AdwMessageDialog *dialog, const char *response, PeWindow *win)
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

  text = g_strdup_printf ("Nueva tabla de particiones %s creada.", table_type_name (type));
  window_toast (win, text);
}

static void
window_confirm_new_table (PeWindow *win, TableType type)
{
  AdwMessageDialog *dialog;
  g_autofree char *heading = g_strdup_printf ("¿Crear una tabla de particiones %s?",
                                              table_type_name (type));

  dialog = ADW_MESSAGE_DIALOG (adw_message_dialog_new (GTK_WINDOW (win), heading,
              "Se quitarán todas las particiones y grupos de volúmenes de la lista. "
              "Es una simulación: no se escribe nada en el disco."));

  adw_message_dialog_add_responses (dialog,
                                    "cancel", "Cancelar",
                                    "clear",  "Borrar todo",
                                    NULL);
  adw_message_dialog_set_response_appearance (dialog, "clear", ADW_RESPONSE_DESTRUCTIVE);
  adw_message_dialog_set_default_response (dialog, "cancel");
  adw_message_dialog_set_close_response (dialog, "cancel");

  g_object_set_data (G_OBJECT (dialog), "pe-table-type",
                     GINT_TO_POINTER ((int) type));
  g_signal_connect (dialog, "response", G_CALLBACK (on_new_table_response), win);
  gtk_window_present (GTK_WINDOW (dialog));
}

/* Paso 1: elegir MBR o GPT. */
static void
on_table_type_response (AdwMessageDialog *dialog, const char *response, PeWindow *win)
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
  AdwMessageDialog *dialog;
  GtkWidget *extra;

  dialog = ADW_MESSAGE_DIALOG (adw_message_dialog_new (GTK_WINDOW (win),
              "Elige el tipo de tabla de particiones",
              "Se usará en el dispositivo vda. En el siguiente paso se te pedirá "
              "confirmar que se borrará todo."));

  extra = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_box_append (GTK_BOX (extra),
                  table_type_info ("MBR (Master Boot Record)",
                                   "https://wiki.archlinux.org/title/Partitioning#Master_Boot_Record",
                                   "Formato clásico para arranque BIOS/Legacy. Hasta 4 "
                                   "particiones primarias y discos de hasta 2 TiB."));
  gtk_box_append (GTK_BOX (extra),
                  table_type_info ("GPT (GUID Partition Table)",
                                   "https://wiki.archlinux.org/title/Partitioning#GUID_Partition_Table",
                                   "Formato moderno, necesario para arranque UEFI. Admite "
                                   "muchas particiones y discos de más de 2 TiB."));
  adw_message_dialog_set_extra_child (dialog, extra);

  adw_message_dialog_add_responses (dialog,
                                    "cancel", "Cancelar",
                                    "mbr",    "MBR",
                                    "gpt",    "GPT",
                                    NULL);
  adw_message_dialog_set_response_appearance (dialog, "gpt", ADW_RESPONSE_SUGGESTED);
  adw_message_dialog_set_default_response (dialog, "gpt");
  adw_message_dialog_set_close_response (dialog, "cancel");

  g_signal_connect (dialog, "response", G_CALLBACK (on_table_type_response), win);
  gtk_window_present (GTK_WINDOW (dialog));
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
      focus = gtk_window_get_focus (GTK_WINDOW (win));
      if (focus != NULL && GTK_IS_EDITABLE (focus))
        return FALSE;

      window_undo (win);
      return TRUE;
    }

  if (keyval != GDK_KEY_Delete && keyval != GDK_KEY_KP_Delete)
    return FALSE;

  if ((state & (GDK_CONTROL_MASK | GDK_ALT_MASK | GDK_SHIFT_MASK | GDK_SUPER_MASK)) != 0)
    return FALSE;

  focus = gtk_window_get_focus (GTK_WINDOW (win));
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
 * GObject
 * --------------------------------------------------------------------- */

static void
pe_window_dispose (GObject *object)
{
  PeWindow *self = PE_WINDOW (object);

  self->updating++;

  gtk_widget_dispose_template (GTK_WIDGET (self), PE_TYPE_WINDOW);

  g_clear_pointer (&self->rows, g_ptr_array_unref);
  g_clear_pointer (&self->undo_stack, g_ptr_array_unref);
  g_clear_pointer (&self->drag_snapshot, snapshot_free);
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
      "/org/example/partitioneditor/pe-window.ui");

  gtk_widget_class_bind_template_child (widget_class, PeWindow, toast_overlay);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, banner);
  gtk_widget_class_bind_template_child (widget_class, PeWindow, device_dropdown);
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
      GtkWidget *title = gtk_label_new (COL_TITLES[c]);

      self->col_groups[c] = gtk_size_group_new (GTK_SIZE_GROUP_HORIZONTAL);
      gtk_label_set_xalign (GTK_LABEL (title), 0.0);
      setup_cell (self, c, title);
      if (c == COL_NAME)
        gtk_widget_set_margin_start (title, 6 + 16 + 6); /* asa + espacio */
      gtk_box_append (self->header_box, title);
    }

  placeholder = gtk_label_new ("Sin particiones");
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
  g_signal_connect (self->partition_bar, "sub-selected",
                    G_CALLBACK (on_bar_sub_selected), self);
  g_signal_connect (self->partition_bar, "sub-resized",
                    G_CALLBACK (on_bar_sub_resized), self);
  g_signal_connect (self->partition_bar, "resize-started",
                    G_CALLBACK (on_bar_resize_started), self);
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

  /* Tecla Supr en cualquier parte de la ventana (si no se está escribiendo). */
  {
    GtkEventController *keys = gtk_event_controller_key_new ();

    g_signal_connect (keys, "key-pressed", G_CALLBACK (on_key_pressed), self);
    gtk_widget_add_controller (GTK_WIDGET (self), keys);
  }

  window_load_initial (self);
}

PeWindow *
pe_window_new (PeApplication *app)
{
  return g_object_new (PE_TYPE_WINDOW, "application", app, NULL);
}
