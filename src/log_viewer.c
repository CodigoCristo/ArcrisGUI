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
} LogViewer;

static void viewer_free(gpointer data)
{
    LogViewer *viewer = data;

    g_free(viewer->plain);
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

static void viewer_show_count(LogViewer *viewer, guint count, gboolean searching)
{
    g_autofree char *text = NULL;

    gtk_widget_remove_css_class(viewer->count_label, "error");

    if (!searching) {
        text = g_strdup("");
    } else if (count == 0) {
        text = g_strdup(i18n_t("Sin coincidencias"));
        gtk_widget_add_css_class(viewer->count_label, "error");
    } else if (count == 1) {
        text = g_strdup(i18n_t("1 coincidencia"));
    } else {
        text = g_strdup_printf(i18n_t("%u coincidencias"), count);
    }

    gtk_label_set_text(GTK_LABEL(viewer->count_label), text);
    gtk_widget_set_sensitive(viewer->previous_button, searching && count > 0);
    gtk_widget_set_sensitive(viewer->next_button, searching && count > 0);
}

/* Salta a la coincidencia anterior o siguiente. VTE selecciona lo encontrado y
 * para eso necesita que la terminal ya esté en pantalla. */
static gboolean viewer_find(LogViewer *viewer, gboolean forward)
{
    if (!gtk_widget_get_realized(GTK_WIDGET(viewer->terminal)))
        return FALSE;

    return forward ? vte_terminal_search_find_next(viewer->terminal)
                   : vte_terminal_search_find_previous(viewer->terminal);
}

/* El texto del buscador cambió: prepara la búsqueda y salta a la coincidencia
 * más cercana al final, que en un registro es lo más reciente. */
static void on_search_changed(GtkSearchEntry *entry, gpointer user_data)
{
    LogViewer *viewer = user_data;
    const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
    g_autofree char *escaped = NULL;
    VteRegex *regex;
    guint count;

    vte_terminal_unselect_all(viewer->terminal);

    if (!text || !*text) {
        vte_terminal_search_set_regex(viewer->terminal, NULL, 0);
        viewer_show_count(viewer, 0, FALSE);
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

    count = count_matches(viewer->plain, text);
    viewer_show_count(viewer, count, TRUE);

    /* Una búsqueda nueva va siempre a la ÚLTIMA coincidencia del registro, que
     * es lo más reciente. VTE busca hacia atrás desde lo que se está viendo:
     * colocándose al principio no hay nada antes, da la vuelta y empieza por
     * el final. Sin esto seguiría desde donde quedó la búsqueda anterior. */
    if (count > 0) {
        GtkAdjustment *scroll = gtk_scrollable_get_vadjustment(GTK_SCROLLABLE(viewer->terminal));

        if (scroll)
            gtk_adjustment_set_value(scroll, gtk_adjustment_get_lower(scroll));
        viewer_find(viewer, FALSE);
    }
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

/* Intro en el buscador: coincidencia anterior (hacia el principio del registro) */
static void on_search_activate(GtkSearchEntry *entry, gpointer user_data)
{
    (void)entry;
    viewer_find(user_data, FALSE);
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
    gtk_widget_set_size_request(viewer->count_label, 130, -1);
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
