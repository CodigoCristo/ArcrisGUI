#include "pe-partition-bar.h"

#include <string.h>

/*
 * PartitionBar: widget GTK4 puro (subclase de GtkWidget) que dibuja
 * una barra horizontal dividida en segmentos proporcionales, igual
 * que la barra superior del particionador de Anaconda/GNOME Disks.
 *
 * El dibujo se hace "a mano" con Cairo. Un segmento con subdivisiones
 * (volumen físico LVM) se pinta con el color del volumen físico y, dentro,
 * con un margen, los volúmenes lógicos como bloques redondeados.
 *
 * Con el mouse se puede:
 *   - hacer clic en un segmento o en un bloque interno para seleccionarlo;
 *   - arrastrar el borde derecho de un segmento (redimensiona la partición);
 *   - arrastrar el borde derecho de un bloque interno (redimensiona el
 *     volumen lógico);
 *   - hacer clic derecho sobre un segmento, un bloque interno o el espacio
 *     libre: se emite "context-menu" y quien escucha decide qué menú
 *     mostrar con partition_bar_show_menu().
 */

struct _PartitionBar
{
  GtkWidget parent_instance;

  GtkWidget *menu_popover; /* menú contextual (su contenido lo pone quien escucha) */

  GArray *segments; /* elementos PartitionSegment */
  int     selected; /* segmento seleccionado, -1 = ninguno */
  guint   selected_sub; /* bloque interno seleccionado, 0 = ninguno */

  /* Redimensionado con el mouse */
  int     resize_index;      /* segmento arrastrado; -1 = no se arrastra */
  guint   resize_sub;        /* 0 = borde del segmento; >0 = id del bloque */
  gboolean resize_left;      /* TRUE = se arrastra el borde IZQUIERDO      */
  double  resize_origin;     /* x donde empieza la zona medida            */
  double  resize_span;       /* ancho de la zona medida                   */
  double  resize_edge_start; /* x del borde al iniciar el arrastre        */
};

/* Distancia (px) a un borde para considerarlo "agarrable". */
#define HANDLE_TOLERANCE 6.0

/* Margen entre el volumen físico y los volúmenes lógicos que contiene. */
#define SUB_PAD    6.0
#define SUB_RADIUS 4.0

enum
{
  SIGNAL_SELECTION_CHANGED,
  SIGNAL_SEGMENT_RESIZED,
  SIGNAL_SEGMENT_LEFT_RESIZED,
  SIGNAL_SUB_SELECTED,
  SIGNAL_SUB_RESIZED,
  SIGNAL_RESIZE_STARTED,
  SIGNAL_CONTEXT_MENU,
  N_SIGNALS
};

static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (PartitionBar, partition_bar, GTK_TYPE_WIDGET)

static void
clear_segment (gpointer data)
{
  PartitionSegment *seg = data;
  g_free (seg->name);
  g_free (seg->sub_fractions);
  g_free (seg->sub_colors);
  g_free (seg->sub_ids);
  g_free (seg->sub_resizable);
  g_strfreev (seg->sub_names);
}

/* ¿Hay sitio para dibujar los bloques internos de un segmento de ancho w? */
static gboolean
has_sub_area (const PartitionSegment *seg, double w)
{
  return seg->n_subs > 0 && w > 2.0 * SUB_PAD + 4.0;
}

/* Dibuja `text` centrado dentro del rectángulo (x, y, w, h), oscuro sobre
 * fondos claros y claro sobre oscuros. Si el texto tiene dos líneas y no
 * cabe entero, prueba solo con la primera (el nombre); si tampoco cabe, no
 * dibuja nada. */
static void
draw_block_label (GtkWidget     *widget,
                  cairo_t       *cr,
                  const char    *text,
                  const GdkRGBA *background,
                  double         x,
                  double         y,
                  double         w,
                  double         h)
{
  const char *newline = strchr (text, '\n');
  g_autofree char *first_line = newline != NULL ? g_strndup (text, newline - text) : NULL;
  const char *candidates[2] = { text, first_line };

  for (guint k = 0; k < G_N_ELEMENTS (candidates); k++)
    {
      PangoLayout *layout;
      PangoAttrList *attrs;
      int text_w, text_h;

      if (candidates[k] == NULL || candidates[k][0] == '\0')
        continue;

      layout = gtk_widget_create_pango_layout (widget, candidates[k]);
      attrs = pango_attr_list_new ();
      pango_attr_list_insert (attrs, pango_attr_scale_new (0.85));
      pango_layout_set_attributes (layout, attrs);
      pango_attr_list_unref (attrs);
      pango_layout_set_alignment (layout, PANGO_ALIGN_CENTER);
      pango_layout_get_pixel_size (layout, &text_w, &text_h);

      if (text_w + 14 <= w && text_h <= h - 2)
        {
          double luminance = 0.299 * background->red + 0.587 * background->green +
                             0.114 * background->blue;

          if (luminance > 0.6)
            cairo_set_source_rgba (cr, 0, 0, 0, 0.80);
          else
            cairo_set_source_rgba (cr, 1, 1, 1, 0.90);

          cairo_move_to (cr, x + (w - text_w) / 2.0, y + (h - text_h) / 2.0);
          pango_cairo_show_layout (cr, layout);
          g_object_unref (layout);
          return;
        }

      g_object_unref (layout);
    }
}

/* --- Selección interna ------------------------------------------------- */

/* Cambia la selección (segmento O bloque interno) y emite UNA señal. */
static void
bar_select (PartitionBar *self, int seg, guint sub)
{
  if (self->selected == seg && self->selected_sub == sub)
    return;

  self->selected = seg;
  self->selected_sub = sub;
  gtk_widget_queue_draw (GTK_WIDGET (self));

  if (sub != 0)
    g_signal_emit (self, signals[SIGNAL_SUB_SELECTED], 0, sub);
  else
    g_signal_emit (self, signals[SIGNAL_SELECTION_CHANGED], 0, seg);
}

/* --- Dibujo --------------------------------------------------------- */

static gboolean segment_left_grabbable (PartitionBar *self, guint i);

static void
rounded_rect_path (cairo_t *cr, double x, double y, double width, double height, double radius)
{
  double degrees = G_PI / 180.0;

  radius = MIN (radius, MIN (width, height) / 2.0);

  cairo_new_sub_path (cr);
  cairo_arc (cr, x + width - radius, y + radius,          radius, -90 * degrees,   0 * degrees);
  cairo_arc (cr, x + width - radius, y + height - radius, radius,   0 * degrees,  90 * degrees);
  cairo_arc (cr, x + radius,         y + height - radius, radius,  90 * degrees, 180 * degrees);
  cairo_arc (cr, x + radius,         y + radius,          radius, 180 * degrees, 270 * degrees);
  cairo_close_path (cr);
}

/* "Agarradera" vertical que indica que el borde se puede arrastrar. */
static void
draw_grip (cairo_t *cr, double gx, double height, double y0, double y1)
{
  cairo_set_line_cap (cr, CAIRO_LINE_CAP_ROUND);

  cairo_set_source_rgba (cr, 0, 0, 0, 0.35);
  cairo_set_line_width (cr, 5.0);
  cairo_move_to (cr, gx, y0);
  cairo_line_to (cr, gx, y1);
  cairo_stroke (cr);

  cairo_set_source_rgba (cr, 1, 1, 1, 0.95);
  cairo_set_line_width (cr, 3.0);
  cairo_move_to (cr, gx, y0);
  cairo_line_to (cr, gx, y1);
  cairo_stroke (cr);

  (void) height;
}

static void
partition_bar_snapshot (GtkWidget *widget, GtkSnapshot *snapshot)
{
  PartitionBar *self = PARTITION_BAR (widget);
  int width  = gtk_widget_get_width (widget);
  int height = gtk_widget_get_height (widget);
  double x = 0.0;
  double radius;
  cairo_t *cr;
  graphene_rect_t bounds;

  if (width <= 0 || height <= 0 || self->segments->len == 0)
    return;

  bounds = GRAPHENE_RECT_INIT (0, 0, width, height);
  cr = gtk_snapshot_append_cairo (snapshot, &bounds);

  radius = height / 4.0;
  cairo_save (cr);
  rounded_rect_path (cr, 0, 0, width, height, radius);
  cairo_clip (cr);

  for (guint i = 0; i < self->segments->len; i++)
    {
      PartitionSegment *seg = &g_array_index (self->segments, PartitionSegment, i);
      double w = seg->fraction * width;

      /* --- el rectángulo del segmento --- */
      cairo_rectangle (cr, x, 0, w, height);
      gdk_cairo_set_source_rgba (cr, &seg->color);
      cairo_fill (cr);

      /* --- bloques internos (volúmenes lógicos) --- */
      if (has_sub_area (seg, w))
        {
          double inner_x = x + SUB_PAD;
          double inner_y = SUB_PAD;
          double inner_w = w - 2.0 * SUB_PAD;
          double inner_h = height - 2.0 * SUB_PAD;
          double sx = inner_x;

          for (guint j = 0; j < seg->n_subs; j++)
            {
              double sw = seg->sub_fractions[j] * inner_w;

              if (sw < 1.0)
                {
                  sx += sw;
                  continue;
                }

              rounded_rect_path (cr, sx + 0.5, inner_y, MAX (sw - 1.0, 0.5),
                                 inner_h, SUB_RADIUS);
              gdk_cairo_set_source_rgba (cr, &seg->sub_colors[j]);
              cairo_fill (cr);

              if (seg->sub_ids[j] != 0 &&
                  seg->sub_ids[j] == self->selected_sub && sw > 6.0)
                {
                  rounded_rect_path (cr, sx + 1.5, inner_y + 1.0,
                                     MAX (sw - 3.0, 0.5), inner_h - 2.0,
                                     SUB_RADIUS);
                  cairo_set_source_rgba (cr, 0, 0, 0, 0.55);
                  cairo_set_line_width (cr, 2.0);
                  cairo_stroke (cr);

                  if (seg->sub_resizable[j])
                    draw_grip (cr, sx + sw - 5.0, height,
                               height * 0.30, height * 0.70);
                }

              /* Nombre y tamaño del bloque (volumen lógico o partición
               * lógica), igual que en los segmentos normales */
              if (seg->sub_ids[j] != 0 && seg->sub_names != NULL &&
                  seg->sub_names[j] != NULL)
                draw_block_label (widget, cr, seg->sub_names[j], &seg->sub_colors[j],
                                  sx, inner_y, sw, inner_h);

              sx += sw;
            }
        }

      /* --- resaltado si el segmento está seleccionado --- */
      if ((int) i == self->selected && w > 4.0)
        {
          cairo_rectangle (cr, x + 1.5, 1.5, w - 3.0, height - 3.0);
          cairo_set_source_rgba (cr, 0, 0, 0, 0.55);
          cairo_set_line_width (cr, 2.0);
          cairo_stroke (cr);

          draw_grip (cr, x + w - 5.0, height, height * 0.28, height * 0.72);
          if (segment_left_grabbable (self, i) && w > 16.0)
            draw_grip (cr, x + 5.0, height, height * 0.28, height * 0.72);
        }

      /* --- texto dentro del segmento (nombre y tamaño, o el espacio
       * libre), centrado, solo si cabe. Los segmentos con bloques internos
       * (LVM, extendida) no llevan texto: lo taparían. --- */
      if (seg->name != NULL && seg->name[0] != '\0' && !has_sub_area (seg, w))
        {
          PangoLayout *layout = gtk_widget_create_pango_layout (widget, seg->name);
          PangoAttrList *attrs = pango_attr_list_new ();
          int text_w, text_h;

          pango_attr_list_insert (attrs, pango_attr_scale_new (0.85));
          pango_layout_set_attributes (layout, attrs);
          pango_attr_list_unref (attrs);
          pango_layout_set_alignment (layout, PANGO_ALIGN_CENTER);
          pango_layout_get_pixel_size (layout, &text_w, &text_h);

          if (text_w + 14 <= w && text_h <= height - 2)
            {
              /* Texto oscuro sobre colores claros y claro sobre oscuros */
              double luminance = 0.299 * seg->color.red + 0.587 * seg->color.green +
                                 0.114 * seg->color.blue;

              if (luminance > 0.6)
                cairo_set_source_rgba (cr, 0, 0, 0, 0.80);
              else
                cairo_set_source_rgba (cr, 1, 1, 1, 0.90);

              cairo_move_to (cr, x + (w - text_w) / 2.0, (height - text_h) / 2.0);
              pango_cairo_show_layout (cr, layout);
            }
          g_object_unref (layout);
        }

      x += w;
    }

  cairo_restore (cr); /* quita el recorte */
  cairo_destroy (cr);
}

static void
partition_bar_measure (GtkWidget      *widget,
                        GtkOrientation  orientation,
                        int             for_size,
                        int            *minimum,
                        int            *natural,
                        int            *minimum_baseline,
                        int            *natural_baseline)
{
  if (orientation == GTK_ORIENTATION_VERTICAL)
    {
      *minimum = 28;
      *natural = 40;
    }
  else
    {
      *minimum = 120;
      *natural = 600;
    }

  *minimum_baseline = -1;
  *natural_baseline = -1;
}

/* --- Redimensionado con el mouse --------------------------------------- */

typedef struct
{
  int    seg;    /* índice del segmento                                  */
  guint  sub;    /* 0 = borde del segmento; >0 = id del bloque interno   */
  double origin; /* x donde empieza la zona sobre la que se mide        */
  double span;   /* ancho de esa zona                                    */
  double edge;   /* x actual del borde                                   */
  gboolean left; /* TRUE = borde izquierdo del segmento                  */
} Handle;

/* El borde izquierdo de un segmento se puede arrastrar si antes tiene
 * espacio libre o es el primero del disco. (Entre dos particiones pegadas
 * el borde común es el derecho de la primera.) */
static gboolean
segment_left_grabbable (PartitionBar *self, guint i)
{
  PartitionSegment *seg = &g_array_index (self->segments, PartitionSegment, i);

  if (seg->free_space)
    return FALSE;

  /* El de la partición seleccionada siempre: aunque esté pegada a la
   * anterior, se puede mover hacia la derecha para dejar un hueco. */
  return i == 0 || (int) i == self->selected ||
         g_array_index (self->segments, PartitionSegment, i - 1).free_space;
}

/* Busca el borde "agarrable" más cercano a x: el borde derecho de un
 * segmento (no libre) o el de un bloque interno redimensionable. En caso
 * de empate gana el bloque interno. */
static gboolean
hit_handle (PartitionBar *self, double x, Handle *out)
{
  int width = gtk_widget_get_width (GTK_WIDGET (self));
  double cursor = 0.0;
  double best = HANDLE_TOLERANCE + 1.0;
  gboolean found = FALSE;

  for (guint i = 0; i < self->segments->len; i++)
    {
      PartitionSegment *seg = &g_array_index (self->segments, PartitionSegment, i);
      double w = seg->fraction * width;
      double right = cursor + w;

      if (!seg->free_space)
        {
          double d = ABS (x - right);

          if (d <= HANDLE_TOLERANCE && d < best)
            {
              best = d;
              found = TRUE;
              if (out != NULL)
                {
                  out->seg    = (int) i;
                  out->sub    = 0;
                  out->origin = cursor;
                  out->span   = width;
                  out->edge   = right;
                  out->left   = FALSE;
                }
            }
        }

      /* Borde izquierdo (posición medida respecto a todo el disco). En el
       * límite entre dos particiones pegadas coincide con el borde derecho
       * de la anterior: gana el de la partición seleccionada. */
      if (segment_left_grabbable (self, i))
        {
          double d = ABS (x - cursor);
          gboolean wins_tie = (int) i == self->selected;

          if (d <= HANDLE_TOLERANCE && (d < best || (wins_tie && d <= best)))
            {
              best = d;
              found = TRUE;
              if (out != NULL)
                {
                  out->seg    = (int) i;
                  out->sub    = 0;
                  out->origin = 0.0;
                  out->span   = width;
                  out->edge   = cursor;
                  out->left   = TRUE;
                }
            }
        }

      if (has_sub_area (seg, w))
        {
          double inner_x = cursor + SUB_PAD;
          double inner_w = w - 2.0 * SUB_PAD;
          double sx = inner_x;

          for (guint j = 0; j < seg->n_subs; j++)
            {
              sx += seg->sub_fractions[j] * inner_w;

              if (seg->sub_resizable[j])
                {
                  double d = ABS (x - sx);

                  if (d <= HANDLE_TOLERANCE && d <= best)
                    {
                      best = d;
                      found = TRUE;
                      if (out != NULL)
                        {
                          out->seg    = (int) i;
                          out->sub    = seg->sub_ids[j];
                          out->origin = inner_x;
                          out->span   = inner_w;
                          out->edge   = sx;
                          out->left   = FALSE;
                        }
                    }
                }
            }
        }

      cursor = right;
    }

  return found;
}

static void
on_motion (GtkEventControllerMotion *controller,
           double                    x,
           double                    y,
           PartitionBar             *self)
{
  gboolean over = self->resize_index >= 0 || hit_handle (self, x, NULL);

  gtk_widget_set_cursor_from_name (GTK_WIDGET (self), over ? "col-resize" : NULL);
}

static void
on_leave (GtkEventControllerMotion *controller, PartitionBar *self)
{
  if (self->resize_index < 0)
    gtk_widget_set_cursor_from_name (GTK_WIDGET (self), NULL);
}

static void
on_drag_begin (GtkGestureDrag *gesture,
               double          start_x,
               double          start_y,
               PartitionBar   *self)
{
  Handle h = { 0 };

  self->resize_index = -1;
  self->resize_sub = 0;
  self->resize_left = FALSE;

  if (!hit_handle (self, start_x, &h))
    return;

  self->resize_index      = h.seg;
  self->resize_sub        = h.sub;
  self->resize_left       = h.left;
  self->resize_origin     = h.origin;
  self->resize_span       = h.span;
  self->resize_edge_start = h.edge;

  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
  gtk_widget_set_cursor_from_name (GTK_WIDGET (self), "col-resize");

  /* Avisa antes de tocar nada: la ventana guarda aquí el estado previo
   * para que todo el arrastre cuente como UN solo paso de "deshacer". */
  g_signal_emit (self, signals[SIGNAL_RESIZE_STARTED], 0);

  if (h.sub != 0)
    bar_select (self, -1, h.sub);
  else
    bar_select (self, h.seg, 0);
}

static void
on_drag_update (GtkGestureDrag *gesture,
                double          offset_x,
                double          offset_y,
                PartitionBar   *self)
{
  double fraction;

  if (self->resize_index < 0 || self->resize_span <= 0.0)
    return;

  fraction = (self->resize_edge_start + offset_x - self->resize_origin) /
             self->resize_span;
  fraction = CLAMP (fraction, 0.0, 1.0);

  /* La ventana valida el valor (límites, espacio libre) y vuelve a
   * llamar a partition_bar_set_segments(). */
  if (self->resize_sub != 0)
    g_signal_emit (self, signals[SIGNAL_SUB_RESIZED], 0,
                   self->resize_index, self->resize_sub, fraction);
  else if (self->resize_left)
    g_signal_emit (self, signals[SIGNAL_SEGMENT_LEFT_RESIZED], 0,
                   self->resize_index, fraction);
  else
    g_signal_emit (self, signals[SIGNAL_SEGMENT_RESIZED], 0,
                   self->resize_index, fraction);
}

static void
on_drag_end (GtkGestureDrag *gesture,
             double          offset_x,
             double          offset_y,
             PartitionBar   *self)
{
  self->resize_index = -1;
  self->resize_sub = 0;
  gtk_widget_set_cursor_from_name (GTK_WIDGET (self), NULL);
}

/* --- Selección por clic ---------------------------------------------- */

static void
on_pressed (GtkGestureClick *gesture,
            int              n_press,
            double           x,
            double           y,
            PartitionBar    *self)
{
  int width = gtk_widget_get_width (GTK_WIDGET (self));
  int height = gtk_widget_get_height (GTK_WIDGET (self));
  double cursor = 0.0;

  /* Si el clic cae sobre un borde, lo maneja el gesto de arrastre. */
  if (hit_handle (self, x, NULL))
    return;

  for (guint i = 0; i < self->segments->len; i++)
    {
      PartitionSegment *seg = &g_array_index (self->segments, PartitionSegment, i);
      double w = seg->fraction * width;

      if (x >= cursor && x < cursor + w)
        {
          /* ¿Sobre un bloque interno (volumen lógico)? */
          if (has_sub_area (seg, w) &&
              y >= SUB_PAD && y <= height - SUB_PAD &&
              x >= cursor + SUB_PAD && x < cursor + w - SUB_PAD)
            {
              double inner_w = w - 2.0 * SUB_PAD;
              double sx = cursor + SUB_PAD;

              for (guint j = 0; j < seg->n_subs; j++)
                {
                  double sw = seg->sub_fractions[j] * inner_w;

                  if (x >= sx && x < sx + sw)
                    {
                      bar_select (self, -1, seg->sub_ids[j]);
                      return;
                    }

                  sx += sw;
                }
            }

          if (!seg->free_space)
            bar_select (self, (int) i, 0);
          return;
        }

      cursor += w;
    }
}

/* --- Menú contextual -------------------------------------------------- */

/* Clic derecho: avisa de qué hay bajo el cursor (segmento, bloque interno
 * o espacio libre). Quien escucha arma el menú y llama a show_menu(). */
static void
on_secondary_pressed (GtkGestureClick *gesture,
                      int              n_press,
                      double           x,
                      double           y,
                      PartitionBar    *self)
{
  int width = gtk_widget_get_width (GTK_WIDGET (self));
  int height = gtk_widget_get_height (GTK_WIDGET (self));
  double cursor = 0.0;

  for (guint i = 0; i < self->segments->len; i++)
    {
      PartitionSegment *seg = &g_array_index (self->segments, PartitionSegment, i);
      double w = seg->fraction * width;

      if (x >= cursor && x < cursor + w)
        {
          guint sub = 0;

          /* ¿Sobre un bloque interno (volumen lógico / partición lógica)? */
          if (has_sub_area (seg, w) &&
              y >= SUB_PAD && y <= height - SUB_PAD &&
              x >= cursor + SUB_PAD && x < cursor + w - SUB_PAD)
            {
              double inner_w = w - 2.0 * SUB_PAD;
              double sx = cursor + SUB_PAD;

              for (guint j = 0; j < seg->n_subs && sub == 0; j++)
                {
                  double sw = seg->sub_fractions[j] * inner_w;

                  if (x >= sx && x < sx + sw)
                    sub = seg->sub_ids[j];
                  sx += sw;
                }
            }

          gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
          g_signal_emit (self, signals[SIGNAL_CONTEXT_MENU], 0,
                         (int) i, sub, seg->free_space, x, y);
          return;
        }

      cursor += w;
    }
}

/* Un widget propio debe colocar sus popovers al recibir su tamaño. */
static void
partition_bar_size_allocate (GtkWidget *widget, int width, int height, int baseline)
{
  PartitionBar *self = PARTITION_BAR (widget);

  if (self->menu_popover != NULL)
    gtk_popover_present (GTK_POPOVER (self->menu_popover));
}

/* --- Boilerplate GObject ---------------------------------------------- */

static void
partition_bar_dispose (GObject *object)
{
  PartitionBar *self = PARTITION_BAR (object);

  g_clear_pointer (&self->menu_popover, gtk_widget_unparent);
  g_clear_pointer (&self->segments, g_array_unref);

  G_OBJECT_CLASS (partition_bar_parent_class)->dispose (object);
}

static void
partition_bar_class_init (PartitionBarClass *klass)
{
  GObjectClass   *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = partition_bar_dispose;

  widget_class->snapshot = partition_bar_snapshot;
  widget_class->measure  = partition_bar_measure;
  widget_class->size_allocate = partition_bar_size_allocate;

  signals[SIGNAL_SELECTION_CHANGED] =
    g_signal_new ("selection-changed",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 1, G_TYPE_INT);

  /* (índice del segmento, nueva fracción 0..1 pedida con el mouse) */
  signals[SIGNAL_SEGMENT_RESIZED] =
    g_signal_new ("segment-resized",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_DOUBLE);

  /* (índice del segmento, nueva posición 0..1 de su borde IZQUIERDO respecto
   * al disco). Solo el primer aviso de un arrastre trae un índice fiable:
   * al aparecer el hueco, los segmentos cambian de posición. */
  signals[SIGNAL_SEGMENT_LEFT_RESIZED] =
    g_signal_new ("segment-left-resized",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 2, G_TYPE_INT, G_TYPE_DOUBLE);

  /* (id del bloque interno) */
  signals[SIGNAL_SUB_SELECTED] =
    g_signal_new ("sub-selected",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 1, G_TYPE_UINT);

  /* (índice del segmento, id del bloque, posición del borde 0..1) */
  signals[SIGNAL_SUB_RESIZED] =
    g_signal_new ("sub-resized",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 3, G_TYPE_INT, G_TYPE_UINT, G_TYPE_DOUBLE);

  /* () -- empieza un arrastre de borde (antes de cualquier resize) */
  signals[SIGNAL_RESIZE_STARTED] =
    g_signal_new ("resize-started",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 0);

  /* (índice del segmento, id del bloque interno o 0, ¿espacio libre?, x, y)
   * -- clic derecho */
  signals[SIGNAL_CONTEXT_MENU] =
    g_signal_new ("context-menu",
                  G_TYPE_FROM_CLASS (klass),
                  G_SIGNAL_RUN_LAST,
                  0, NULL, NULL, NULL,
                  G_TYPE_NONE, 5, G_TYPE_INT, G_TYPE_UINT, G_TYPE_BOOLEAN,
                  G_TYPE_DOUBLE, G_TYPE_DOUBLE);

  gtk_widget_class_set_css_name (widget_class, "partitionbar");
}

static void
partition_bar_init (PartitionBar *self)
{
  GtkGesture *click, *drag;
  GtkEventController *motion;

  self->segments = g_array_new (FALSE, TRUE, sizeof (PartitionSegment));
  g_array_set_clear_func (self->segments, clear_segment);
  self->selected = -1;
  self->selected_sub = 0;
  self->resize_index = -1;
  self->resize_sub = 0;

  click = gtk_gesture_click_new ();
  g_signal_connect (click, "pressed", G_CALLBACK (on_pressed), self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (click));

  drag = gtk_gesture_drag_new ();
  g_signal_connect (drag, "drag-begin",  G_CALLBACK (on_drag_begin),  self);
  g_signal_connect (drag, "drag-update", G_CALLBACK (on_drag_update), self);
  g_signal_connect (drag, "drag-end",    G_CALLBACK (on_drag_end),    self);
  gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (drag));

  /* Clic derecho: menú contextual */
  {
    GtkGesture *secondary = gtk_gesture_click_new ();

    gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (secondary), GDK_BUTTON_SECONDARY);
    g_signal_connect (secondary, "pressed", G_CALLBACK (on_secondary_pressed), self);
    gtk_widget_add_controller (GTK_WIDGET (self), GTK_EVENT_CONTROLLER (secondary));

    self->menu_popover = gtk_popover_new ();
    gtk_widget_set_parent (self->menu_popover, GTK_WIDGET (self));
  }

  motion = gtk_event_controller_motion_new ();
  g_signal_connect (motion, "motion", G_CALLBACK (on_motion), self);
  g_signal_connect (motion, "leave",  G_CALLBACK (on_leave),  self);
  gtk_widget_add_controller (GTK_WIDGET (self), motion);
}

/* --- API pública -------------------------------------------------------- */

PartitionBar *
partition_bar_new (void)
{
  return g_object_new (PARTITION_TYPE_BAR, NULL);
}

/* Reemplaza los segmentos. Conserva la selección actual si sigue siendo
 * válida (no emite señales). Los nombres y arreglos se copian. */
void
partition_bar_set_segments (PartitionBar     *self,
                             PartitionSegment *segments,
                             guint             n_segments)
{
  int keep;
  guint keep_sub;

  g_return_if_fail (PARTITION_IS_BAR (self));

  keep = self->selected;
  keep_sub = self->selected_sub;

  g_array_set_size (self->segments, 0);

  for (guint i = 0; i < n_segments; i++)
    {
      PartitionSegment seg = segments[i];
      guint n = segments[i].n_subs;

      seg.name = g_strdup (segments[i].name);
      seg.sub_fractions = n > 0
        ? g_memdup2 (segments[i].sub_fractions, n * sizeof (double)) : NULL;
      seg.sub_colors = n > 0
        ? g_memdup2 (segments[i].sub_colors, n * sizeof (GdkRGBA)) : NULL;
      seg.sub_ids = n > 0
        ? g_memdup2 (segments[i].sub_ids, n * sizeof (guint)) : NULL;
      seg.sub_resizable = n > 0
        ? g_memdup2 (segments[i].sub_resizable, n * sizeof (gboolean)) : NULL;
      seg.sub_names = n > 0 ? g_strdupv (segments[i].sub_names) : NULL;
      g_array_append_val (self->segments, seg);
    }

  if (keep >= (int) n_segments || (keep >= 0 && segments[keep].free_space))
    keep = -1;

  if (keep_sub != 0)
    {
      gboolean found = FALSE;

      for (guint i = 0; i < n_segments && !found; i++)
        for (guint j = 0; j < segments[i].n_subs && !found; j++)
          found = segments[i].sub_ids[j] == keep_sub;

      if (!found)
        keep_sub = 0;
    }

  self->selected = keep;
  self->selected_sub = keep_sub;
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

int
partition_bar_get_selected (PartitionBar *self)
{
  g_return_val_if_fail (PARTITION_IS_BAR (self), -1);

  return self->selected;
}

/* Selecciona un segmento (o nada con -1). Deselecciona cualquier bloque
 * interno. */
void
partition_bar_set_selected (PartitionBar *self, int index)
{
  g_return_if_fail (PARTITION_IS_BAR (self));

  if (index < -1 || index >= (int) self->segments->len)
    return;

  if (index >= 0 &&
      g_array_index (self->segments, PartitionSegment, index).free_space)
    return;

  bar_select (self, index, 0);
}

guint
partition_bar_get_selected_sub (PartitionBar *self)
{
  g_return_val_if_fail (PARTITION_IS_BAR (self), 0);

  return self->selected_sub;
}

/* Selecciona un bloque interno (0 = ninguno). Deselecciona el segmento. */
void
partition_bar_set_selected_sub (PartitionBar *self, guint id)
{
  g_return_if_fail (PARTITION_IS_BAR (self));

  bar_select (self, -1, id);
}

/* Muestra `content` como menú contextual en el punto (x, y) de la barra. */
void
partition_bar_show_menu (PartitionBar *self, GtkWidget *content, double x, double y)
{
  GdkRectangle rect = { (int) x, (int) y, 1, 1 };

  g_return_if_fail (PARTITION_IS_BAR (self));

  gtk_popover_set_child (GTK_POPOVER (self->menu_popover), content);
  gtk_popover_set_pointing_to (GTK_POPOVER (self->menu_popover), &rect);
  gtk_popover_popup (GTK_POPOVER (self->menu_popover));
}

void
partition_bar_hide_menu (PartitionBar *self)
{
  g_return_if_fail (PARTITION_IS_BAR (self));

  gtk_popover_popdown (GTK_POPOVER (self->menu_popover));
}
