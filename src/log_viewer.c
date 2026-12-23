#include "log_viewer.h"
#include "config.h"
#include "i18n.h"

#include <adwaita.h>
#include <vte/vte.h>
#include <string.h>

/* Opciones de las expresiones regulares de VTE (son las de PCRE2) */
#define PCRE2_CODE_UNIT_WIDTH 8
#include <pcre2.h>

typedef struct {
    VteTerminal *terminal;
    GtkWidget   *entry;
    GtkWidget   *count_label;
    GtkWidget   *previous_button;
    GtkWidget   *next_button;
    char        *plain;         /* el registro sin códigos de color, para contar */
    char        *screen_text;   /* el registro tal como lo muestra la terminal    */
    guint        total;         /* coincidencias de la búsqueda actual            */
    guint        current;       /* en cuál está (1 = la primera del registro)     */
} LogViewer;

static void viewer_free(gpointer data)
{
    LogViewer *viewer = data;

    g_free(viewer->plain);
    g_free(viewer->screen_text);
    g_free(viewer);
}

/* Quita del registro lo que no es texto: secuencias de color y de control de
 * la terminal (ESC [ … letra, ESC ] … BEL) y los retornos de carro. */
static char *strip_terminal_codes(const char *text, gsize length)
{
    GString *plain = g_string_sized_new(length);
    const char *p = text, *end = text + length;

    while (p < end) {
        if (*p == '\x1b' && p + 1 < end) {
            if (p[1] == '[') {                       /* CSI: acaba en una letra */
                p += 2;
                while (p < end && !g_ascii_isalpha(*p)) p++;
                if (p < end) p++;
                continue;
            }
            if (p[1] == ']') {                       /* OSC: acaba en BEL o ESC \ */
                p += 2;
                while (p < end && *p != '\a' && *p != '\x1b') p++;
                if (p < end && *p == '\x1b') p++;
                if (p < end) p++;
                continue;
            }
            p += 2;                                  /* cualquier otra de dos bytes */
            continue;
        }
        if (*p != '\r' && *p != '\0')
            g_string_append_c(plain, *p);
        p++;
    }

    {
        /* Bytes que no sean UTF-8 válido romperían la búsqueda */
        char *valid = g_utf8_make_valid(plain->str, plain->len);

        g_string_free(plain, TRUE);
        return valid;
    }
}

/* Cuántas veces aparece `needle` en el registro, sin distinguir mayúsculas. */
static guint count_matches(const char *plain, const char *needle)
{
    g_autofree char *escaped = g_regex_escape_string(needle, -1);
    GRegex *regex = g_regex_new(escaped, G_REGEX_CASELESS | G_REGEX_OPTIMIZE, 0, NULL);
    GMatchInfo *match = NULL;
    guint count = 0;

    if (!regex)
        return 0;

    g_regex_match(regex, plain, 0, &match);
    while (g_match_info_matches(match)) {
        count++;
        if (!g_match_info_next(match, NULL))
            break;
    }

    g_match_info_free(match);
    g_regex_unref(regex);
    return count;
}

/* El texto del registro tal como lo tiene la terminal: es donde busca VTE.
 * No es igual que el archivo: una barra de progreso de pacman se escribe
 * cientos de veces en el archivo pero ocupa una sola línea en pantalla, y
 * contando en el archivo saldrían coincidencias de más. Si la terminal aún
 * no tiene el texto (no ha llegado a mostrarse), se usa el del archivo. */
static const char *viewer_text(LogViewer *viewer)
{
    if (!viewer->screen_text) {
        GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(viewer->terminal));

        if (scroll && gtk_adjustment_get_upper(scroll) > gtk_adjustment_get_lower(scroll)) {
            char *text = vte_terminal_get_text_range_format(
                viewer->terminal, VTE_FORMAT_TEXT,
                (long)gtk_adjustment_get_lower(scroll), 0,
                (long)gtk_adjustment_get_upper(scroll),
                vte_terminal_get_column_count(viewer->terminal), NULL);

            if (text && *text)
                viewer->screen_text = text;
            else
                g_free(text);
        }
    }

    return viewer->screen_text ? viewer->screen_text : viewer->plain;
}

/* «3/16 de coincidencias», «Sin coincidencias» o nada si no se busca */
static void viewer_show_count(LogViewer *viewer, gboolean searching)
{
    g_autofree char *text = NULL;

    gtk_widget_remove_css_class(viewer->count_label, "error");

    if (!searching) {
        text = g_strdup("");
    } else if (viewer->total == 0) {
        text = g_strdup(i18n_t("Sin coincidencias"));
        gtk_widget_add_css_class(viewer->count_label, "error");
    } else {
        text = g_strdup_printf(i18n_t("%u/%u de coincidencias"), viewer->current, viewer->total);
    }

    gtk_label_set_text(GTK_LABEL(viewer->count_label), text);
    gtk_widget_set_sensitive(viewer->previous_button, searching && viewer->total > 0);
    gtk_widget_set_sensitive(viewer->next_button, searching && viewer->total > 0);
}

/* Salta a la coincidencia anterior o siguiente y actualiza «3/16». VTE
 * selecciona lo encontrado, y para eso la terminal ya tiene que estar en
 * pantalla. Las coincidencias van en el orden del registro y, al llegar a un
 * extremo, sigue por el otro. */
static gboolean viewer_find(LogViewer *viewer, gboolean forward)
{
    gboolean found;

    if (viewer->total == 0 || !gtk_widget_get_realized(GTK_WIDGET(viewer->terminal)))
        return FALSE;

    found = forward ? vte_terminal_search_find_next(viewer->terminal)
                    : vte_terminal_search_find_previous(viewer->terminal);
    if (found) {
        if (forward)
            viewer->current = viewer->current % viewer->total + 1;
        else
            viewer->current = (viewer->current + viewer->total - 2) % viewer->total + 1;
        viewer_show_count(viewer, TRUE);
    }
    return found;
}

/* El texto del buscador cambió: prepara la búsqueda y salta a la PRIMERA
 * coincidencia del registro, que queda como «1/N». */
static void on_search_changed(GtkSearchEntry *entry, gpointer user_data)
{
    LogViewer *viewer = user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
    g_autofree char *escaped = NULL;
    VteRegex *regex;

    vte_terminal_unselect_all(viewer->terminal);
    viewer->total = 0;
    viewer->current = 0;

    if (!text || !*text) {
        vte_terminal_search_set_regex(viewer->terminal, NULL, 0);
        viewer_show_count(viewer, FALSE);
        return;
    }

    /* Se busca el texto literal (los puntos, paréntesis… no son comodines) */
    escaped = g_regex_escape_string(text, -1);
    regex = vte_regex_new_for_search(escaped, -1,
                                     PCRE2_UTF | PCRE2_NO_UTF_CHECK |
                                     PCRE2_MULTILINE | PCRE2_CASELESS, NULL);
    vte_terminal_search_set_regex(viewer->terminal, regex, 0);
    if (regex)
        vte_regex_unref(regex);

    viewer->total = count_matches(viewer_text(viewer), text);

    /* Sin nada seleccionado, VTE busca hacia delante desde lo que se está
     * viendo. Colocándose al principio del registro, la primera que encuentra
     * es la primera de todas: a partir de ahí «siguiente» y «anterior» van de
     * una en una y el número se puede llevar la cuenta. */
    if (viewer->total > 0) {
        GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(viewer->terminal));

        if (scroll)
            gtk_adjustment_set_value(scroll, gtk_adjustment_get_lower(scroll));
        viewer->current = 0;                     /* viewer_find lo deja en 1 */
        if (!viewer_find(viewer, TRUE))
            viewer->current = 1;
    }
    viewer_show_count(viewer, TRUE);
}

static void on_previous_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    viewer_find(user_data, FALSE);
}

static void on_next_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    viewer_find(user_data, TRUE);
}

/* Intro en el buscador: coincidencia siguiente */
static void on_search_activate(GtkSearchEntry *entry, gpointer user_data)
{
    (void)entry;
    viewer_find(user_data, TRUE);
}

/* GtkSearchEntry emite estas señales con Ctrl+G / Ctrl+Mayús+G */
static void on_search_next_match(GtkSearchEntry *entry, gpointer user_data)
{
    (void)entry;
    viewer_find(user_data, TRUE);
}

static void on_search_previous_match(GtkSearchEntry *entry, gpointer user_data)
{
    (void)entry;
    viewer_find(user_data, FALSE);
}

static GtkWidget *icon_button(const char *icon, const char *tooltip)
{
    GtkWidget *button = gtk_button_new_from_icon_name(icon);

    gtk_widget_add_css_class(button, "flat");
    gtk_widget_set_tooltip_text(button, tooltip);
    gtk_widget_set_sensitive(button, FALSE);
    return button;
}

void log_viewer_present(GtkWidget *parent)
{
    LogViewer *viewer = g_new0(LogViewer, 1);
    g_autofree char *log_path = g_build_filename(g_get_home_dir(), "install.log", NULL);
    char *log_content = NULL;
    gsize log_length = 0;
    GtkWidget *terminal, *scrolled, *search_box, *toolbar_view;
    GdkRGBA fg_color, bg_color;
    PangoFontDescription *font_desc;
    AdwDialog *dialog;

    /* ── Terminal de solo lectura ── */
    terminal = vte_terminal_new();
    viewer->terminal = VTE_TERMINAL(terminal);

    vte_terminal_set_scrollback_lines(viewer->terminal, -1);      /* todo el registro */
    vte_terminal_set_input_enabled(viewer->terminal, FALSE);
    vte_terminal_set_scroll_on_output(viewer->terminal, FALSE);
    vte_terminal_set_audible_bell(viewer->terminal, FALSE);
    vte_terminal_set_cursor_blink_mode(viewer->terminal, VTE_CURSOR_BLINK_OFF);
    vte_terminal_search_set_wrap_around(viewer->terminal, TRUE);

    /* Mismo aspecto que el registro detallado de la instalación */
    gdk_rgba_parse(&fg_color, "#FFFFFF");
    gdk_rgba_parse(&bg_color, "#1E1E1E");
    vte_terminal_set_colors(viewer->terminal, &fg_color, &bg_color, NULL, 0);

    font_desc = pango_font_description_from_string("Monospace 11");
    vte_terminal_set_font(viewer->terminal, font_desc);
    pango_font_description_free(font_desc);

    if (g_file_get_contents(log_path, &log_content, &log_length, NULL)) {
        vte_terminal_feed(viewer->terminal, log_content, (gssize)log_length);
        viewer->plain = strip_terminal_codes(log_content, log_length);
        g_free(log_content);
    } else {
        const char *message = i18n_t("(No se pudo leer el archivo de registro.)");

        vte_terminal_feed(viewer->terminal, message, -1);
        viewer->plain = g_strdup("");
    }

    scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), terminal);
    gtk_widget_set_vexpand(scrolled, TRUE);

    /* ── Buscador ── */
    viewer->entry = gtk_search_entry_new();
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(viewer->entry),
        i18n_t("Buscar en el registro (por ejemplo: error)"));
    gtk_search_entry_set_search_delay(GTK_SEARCH_ENTRY(viewer->entry), 150);
    gtk_widget_set_hexpand(viewer->entry, TRUE);

    viewer->previous_button = icon_button("go-up-symbolic", i18n_t("Coincidencia anterior"));
    viewer->next_button = icon_button("go-down-symbolic", i18n_t("Coincidencia siguiente"));

    viewer->count_label = gtk_label_new("");
    gtk_widget_add_css_class(viewer->count_label, "dim-label");
    gtk_widget_add_css_class(viewer->count_label, "numeric");
    gtk_widget_set_size_request(viewer->count_label, 190, -1);
    gtk_label_set_xalign(GTK_LABEL(viewer->count_label), 1.0f);

    search_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(search_box, 12);
    gtk_widget_set_margin_end(search_box, 12);
    gtk_widget_set_margin_top(search_box, 6);
    gtk_widget_set_margin_bottom(search_box, 6);
    gtk_box_append(GTK_BOX(search_box), viewer->entry);
    gtk_box_append(GTK_BOX(search_box), viewer->previous_button);
    gtk_box_append(GTK_BOX(search_box), viewer->next_button);
    gtk_box_append(GTK_BOX(search_box), viewer->count_label);

    g_signal_connect(viewer->entry, "search-changed", G_CALLBACK(on_search_changed), viewer);
    g_signal_connect(viewer->entry, "activate", G_CALLBACK(on_search_activate), viewer);
    g_signal_connect(viewer->entry, "next-match", G_CALLBACK(on_search_next_match), viewer);
    g_signal_connect(viewer->entry, "previous-match", G_CALLBACK(on_search_previous_match), viewer);
    g_signal_connect(viewer->previous_button, "clicked", G_CALLBACK(on_previous_clicked), viewer);
    g_signal_connect(viewer->next_button, "clicked", G_CALLBACK(on_next_clicked), viewer);

    /* ── Diálogo ── */
    toolbar_view = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar_view), adw_header_bar_new());
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar_view), search_box);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbar_view), scrolled);

    dialog = adw_dialog_new();
    adw_dialog_set_title(dialog, i18n_t("Registro de la instalación"));
    adw_dialog_set_content_width(dialog, 1000);
    adw_dialog_set_content_height(dialog, 640);
    adw_dialog_set_child(dialog, toolbar_view);
    adw_dialog_set_focus(dialog, viewer->entry);

    /* El visor vive lo que viva el diálogo */
    g_object_set_data_full(G_OBJECT(dialog), "log-viewer", viewer, viewer_free);

    adw_dialog_present(dialog, parent);
}
