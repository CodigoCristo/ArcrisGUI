#include "window_extras.h"
#include "config.h"
#include "variables_utils.h"
#include "i18n.h"
#include <string.h>

/* Una opción de una lista de botones de opción */
typedef struct {
    const char *id;        /* valor que se guarda en variables.sh */
    const char *title;     /* nombre propio, no se traduce (salvo translate_title) */
    const char *subtitle;  /* texto en español, clave de traducción */
    gboolean    uefi_only;
    gboolean    translate_title;
} ExtrasOption;

static const ExtrasOption BOOTLOADERS[] = {
    { "grub",         "GRUB",         "El clásico, funciona en BIOS y UEFI",        FALSE, FALSE },
    { "refind",       "rEFInd",       "Menú de arranque gráfico (solo UEFI)",       TRUE,  FALSE },
    { "systemd-boot", "systemd-boot", "Sencillo y ligero (solo UEFI)",              TRUE,  FALSE },
    { "limine",       "Limine",       "Moderno y rápido, funciona en BIOS y UEFI",  FALSE, FALSE },
};

static const ExtrasOption SHELLS[] = {
    { "bash", "bash", "El shell clásico de Linux",                 FALSE, FALSE },
    { "dash", "dash", "Mínimo y rápido, compatible con POSIX",     FALSE, FALSE },
    { "ksh",  "ksh",  "KornShell, el clásico de Unix",             FALSE, FALSE },
    { "fish", "fish", "Amigable, con sugerencias y colores",       FALSE, FALSE },
    { "zsh",  "zsh",  "Potente y personalizable, con complementos", FALSE, FALSE },
};

static const ExtrasOption DISPLAY_MANAGERS[] = {
    { "auto",    "Automático", "El que mejor combina con el escritorio que elijas",  FALSE, TRUE  },
    { "sddm",    "SDDM",       "Gestor de inicio gráfico",                           FALSE, FALSE },
    { "lightdm", "LightDM",    "Gestor de inicio gráfico y ligero",                  FALSE, FALSE },
    { "atrium",  "atrium",     "Gestor de inicio para Wayland con multiseat (AUR)",  FALSE, FALSE },
    { "ly",      "ly",         "Gestor de inicio en consola (experimental)",         FALSE, FALSE },
    { "lemurs",  "lemurs",     "Gestor de inicio en consola escrito en Rust",        FALSE, FALSE },
};

/* Animación de arranque. Los dos temas de Arch vienen con el instalador
 * (data/bash/config/plymouth; ver data/bash/arranque/plymouth.sh). */
static const ExtrasOption PLYMOUTH_THEMES[] = {
    { "none",    "Ninguno",          "Arranque normal, con los mensajes del sistema",           FALSE, TRUE  },
    { "classic", "Plymouth clásico", "La animación que trae Plymouth por defecto",              FALSE, TRUE  },
    { "arch",    "Plymouth Arch",    "Logo de Arch con su nombre y tres puntos de carga",       FALSE, FALSE },
    { "darwin",  "Plymouth Darwin",  "Logo de Arch en blanco con un círculo de carga",          FALSE, FALSE },
};

#define EXTRAS_MAX_OPTIONS 8

/* Lista de botones de opción construida a partir de una tabla */
typedef struct {
    const ExtrasOption *options;
    guint n;
    AdwExpanderRow *expander;   /* su subtítulo muestra la opción elegida */
    AdwActionRow *rows[EXTRAS_MAX_OPTIONS];
    GtkCheckButton *checks[EXTRAS_MAX_OPTIONS];
} ExtrasRadioList;

struct _WindowExtrasData {
    GtkWindow *window;
    GtkBuilder *builder;

    GtkButton *close_button;
    GtkButton *save_button;
    AdwWindowTitle *window_title;

    AdwPreferencesGroup *boot_group;
    AdwPreferencesGroup *plymouth_group;
    AdwPreferencesGroup *tools_group;

    ExtrasRadioList bootloaders;
    ExtrasRadioList shells;
    ExtrasRadioList display_managers;
    ExtrasRadioList plymouth_themes;
    AdwSwitchRow *yay_switch;
    AdwSwitchRow *paru_switch;
    AdwSwitchRow *flatpak_switch;

    gboolean is_uefi;
};

static WindowExtrasData *g_extras_instance = NULL;

const char *window_extras_option_title(const char *variable, const char *id)
{
    const ExtrasOption *options = NULL;
    guint n = 0;

    if (g_strcmp0(variable, "BOOTLOADER") == 0) {
        options = BOOTLOADERS; n = G_N_ELEMENTS(BOOTLOADERS);
    } else if (g_strcmp0(variable, "SYSTEM_SHELL") == 0) {
        options = SHELLS; n = G_N_ELEMENTS(SHELLS);
    } else if (g_strcmp0(variable, "DISPLAY_MANAGER") == 0) {
        options = DISPLAY_MANAGERS; n = G_N_ELEMENTS(DISPLAY_MANAGERS);
    } else if (g_strcmp0(variable, "PLYMOUTH") == 0) {
        options = PLYMOUTH_THEMES; n = G_N_ELEMENTS(PLYMOUTH_THEMES);
    }

    for (guint i = 0; i < n; i++)
        if (g_strcmp0(options[i].id, id) == 0)
            return options[i].translate_title ? i18n_t(options[i].title) : options[i].title;
    return id;
}

static gboolean extras_is_uefi(void)
{
    return g_file_test("/sys/firmware/efi", G_FILE_TEST_IS_DIR);
}

static gboolean extras_bootloader_available(const char *id, gboolean is_uefi)
{
    for (guint i = 0; i < G_N_ELEMENTS(BOOTLOADERS); i++)
        if (g_strcmp0(BOOTLOADERS[i].id, id) == 0)
            return is_uefi || !BOOTLOADERS[i].uefi_only;
    return FALSE;
}

static gboolean extras_get_bool(const char *name)
{
    g_autofree gchar *value = vars_get(name);
    return g_strcmp0(value, "true") == 0;
}

static const char *extras_radio_selected(ExtrasRadioList *list);

/* Muestra en el desplegable el nombre de la opción elegida */
static void extras_radio_update_subtitle(ExtrasRadioList *list)
{
    const char *id = extras_radio_selected(list);
    for (guint i = 0; i < list->n; i++) {
        if (g_strcmp0(list->options[i].id, id) != 0)
            continue;
        adw_expander_row_set_subtitle(list->expander, list->options[i].translate_title
            ? i18n_t(list->options[i].title) : list->options[i].title);
    }
}

static void on_extras_radio_toggled(GtkCheckButton *check, gpointer user_data)
{
    if (gtk_check_button_get_active(check))
        extras_radio_update_subtitle(user_data);
}

static void extras_radio_build(ExtrasRadioList *list, AdwExpanderRow *expander,
                               const ExtrasOption *options, guint n, gboolean is_uefi)
{
    list->expander = expander;
    list->options = options;
    list->n = MIN(n, EXTRAS_MAX_OPTIONS);

    for (guint i = 0; i < list->n; i++) {
        GtkWidget *check = gtk_check_button_new();
        gtk_widget_set_valign(check, GTK_ALIGN_CENTER);
        if (i > 0)
            gtk_check_button_set_group(GTK_CHECK_BUTTON(check), list->checks[0]);

        GtkWidget *row = adw_action_row_new();
        adw_preferences_row_set_title(ADW_PREFERENCES_ROW(row), options[i].title);
        adw_action_row_add_prefix(ADW_ACTION_ROW(row), check);
        adw_action_row_set_activatable_widget(ADW_ACTION_ROW(row), check);
        /* En BIOS no se puede elegir lo que solo funciona con UEFI */
        gtk_widget_set_sensitive(row, is_uefi || !options[i].uefi_only);
        adw_expander_row_add_row(expander, row);

        list->rows[i] = ADW_ACTION_ROW(row);
        list->checks[i] = GTK_CHECK_BUTTON(check);
        g_signal_connect(check, "toggled", G_CALLBACK(on_extras_radio_toggled), list);
    }
}

/* Marca la opción `id`; si no existe o no está disponible, la primera. */
static void extras_radio_select(ExtrasRadioList *list, const char *id)
{
    guint selected = 0;
    for (guint i = 0; i < list->n; i++)
        if (g_strcmp0(list->options[i].id, id) == 0 &&
            gtk_widget_get_sensitive(GTK_WIDGET(list->rows[i])))
            selected = i;
    gtk_check_button_set_active(list->checks[selected], TRUE);
    extras_radio_update_subtitle(list);
}

static const char *extras_radio_selected(ExtrasRadioList *list)
{
    for (guint i = 0; i < list->n; i++)
        if (gtk_check_button_get_active(list->checks[i]))
            return list->options[i].id;
    return list->options[0].id;
}

static void extras_radio_update_language(ExtrasRadioList *list)
{
    for (guint i = 0; i < list->n; i++) {
        if (list->options[i].translate_title)
            adw_preferences_row_set_title(ADW_PREFERENCES_ROW(list->rows[i]),
                i18n_t(list->options[i].title));
        adw_action_row_set_subtitle(list->rows[i], i18n_t(list->options[i].subtitle));
    }
    extras_radio_update_subtitle(list);
}

/* Lleva a los controles lo que hay guardado (descarta lo no guardado). */
static void extras_load_from_variables(WindowExtrasData *data)
{
    g_autofree gchar *bootloader = vars_get("BOOTLOADER");
    g_autofree gchar *dm = vars_get("DISPLAY_MANAGER");
    g_autofree gchar *shell = vars_get("SYSTEM_SHELL");
    extras_radio_select(&data->bootloaders, bootloader);
    extras_radio_select(&data->shells, shell);
    extras_radio_select(&data->display_managers, dm);
    g_autofree gchar *plymouth = vars_get("PLYMOUTH");
    extras_radio_select(&data->plymouth_themes, plymouth);

    adw_switch_row_set_active(data->yay_switch,     extras_get_bool("INSTALL_YAY"));
    adw_switch_row_set_active(data->paru_switch,    extras_get_bool("INSTALL_PARU"));
    adw_switch_row_set_active(data->flatpak_switch, extras_get_bool("INSTALL_FLATPAK"));
}

#define BOOTLOADER_COMMENT "Gestor de arranque (grub, refind, systemd-boot, limine)"
#define SHELL_COMMENT "Shell del sistema (bash, dash, ksh, fish, zsh)"
#define DM_COMMENT "Gestor de inicio (auto = el propio de cada escritorio, sddm, lightdm, atrium, ly, lemurs)"
#define PLYMOUTH_COMMENT "Animación de arranque Plymouth (none, classic, arch, darwin)"

static void extras_apply_save(GString *content, gpointer user_data)
{
    WindowExtrasData *data = user_data;

    vars_upsert_after_with_comment(content, "BOOTLOADER",
        extras_radio_selected(&data->bootloaders), "DRIVER_BLUETOOTH", BOOTLOADER_COMMENT);
    vars_upsert_after_with_comment(content, "SYSTEM_SHELL",
        extras_radio_selected(&data->shells), "BOOTLOADER", SHELL_COMMENT);
    vars_upsert_after_with_comment(content, "DISPLAY_MANAGER",
        extras_radio_selected(&data->display_managers), "SYSTEM_SHELL", DM_COMMENT);
    vars_upsert_after_with_comment(content, "PLYMOUTH",
        extras_radio_selected(&data->plymouth_themes), "DISPLAY_MANAGER", PLYMOUTH_COMMENT);
    vars_upsert_after_with_comment(content, "INSTALL_YAY",
        adw_switch_row_get_active(data->yay_switch) ? "true" : "false",
        "PLYMOUTH", "Herramientas extras");
    vars_upsert_after(content, "INSTALL_PARU",
        adw_switch_row_get_active(data->paru_switch) ? "true" : "false", "INSTALL_YAY");
    vars_upsert_after(content, "INSTALL_FLATPAK",
        adw_switch_row_get_active(data->flatpak_switch) ? "true" : "false", "INSTALL_PARU");
}

/* Guarda lo elegido y oculta la ventana. Se sale siempre por aquí, sea con
 * «Guardar», con «Cerrar» o cerrando la ventana desde el gestor de ventanas:
 * antes solo guardaba «Guardar», y quien elegía algo y pulsaba «Cerrar» lo
 * perdía sin darse cuenta (p. ej. LightDM, que luego no se instalaba). */
static void extras_save_and_hide(WindowExtrasData *data)
{
    vars_update(extras_apply_save, data);
    LOG_INFO("Extras guardados en variables.sh");
    gtk_widget_set_visible(GTK_WIDGET(data->window), FALSE);
}

static void on_extras_close_clicked(GtkButton *button, gpointer user_data)
{
    extras_save_and_hide(user_data);
}

static gboolean on_extras_close_request(GtkWindow *window, gpointer user_data)
{
    extras_save_and_hide(user_data);
    return TRUE;    /* ya está oculta: que GTK no haga nada más */
}

static void on_extras_save_clicked(GtkButton *button, gpointer user_data)
{
    extras_save_and_hide(user_data);
}

static WindowExtrasData *window_extras_new(void)
{
    WindowExtrasData *data = g_new0(WindowExtrasData, 1);
    GtkBuilder *b = gtk_builder_new_from_resource("/org/gtk/arcris/window_extras.ui");
    data->builder = b;

#define OBJ(name) gtk_builder_get_object(b, name)
    data->window           = GTK_WINDOW(OBJ("ExtrasWindow"));
    data->close_button     = GTK_BUTTON(OBJ("close_button"));
    data->save_button      = GTK_BUTTON(OBJ("save_button"));
    data->window_title     = ADW_WINDOW_TITLE(OBJ("extras_window_title"));
    data->boot_group       = ADW_PREFERENCES_GROUP(OBJ("boot_group"));
    AdwExpanderRow *bootloader_expander = ADW_EXPANDER_ROW(OBJ("bootloader_expander"));
    AdwExpanderRow *dm_expander         = ADW_EXPANDER_ROW(OBJ("dm_expander"));
    AdwExpanderRow *shell_expander      = ADW_EXPANDER_ROW(OBJ("shell_expander"));
    AdwExpanderRow *plymouth_expander   = ADW_EXPANDER_ROW(OBJ("plymouth_expander"));
    data->plymouth_group   = ADW_PREFERENCES_GROUP(OBJ("plymouth_group"));
    data->tools_group      = ADW_PREFERENCES_GROUP(OBJ("tools_group"));
    data->yay_switch       = ADW_SWITCH_ROW(OBJ("yay_switch"));
    data->paru_switch      = ADW_SWITCH_ROW(OBJ("paru_switch"));
    data->flatpak_switch   = ADW_SWITCH_ROW(OBJ("flatpak_switch"));
#undef OBJ

    data->is_uefi = extras_is_uefi();
    extras_radio_build(&data->bootloaders, bootloader_expander,
                       BOOTLOADERS, G_N_ELEMENTS(BOOTLOADERS), data->is_uefi);
    extras_radio_build(&data->shells, shell_expander,
                       SHELLS, G_N_ELEMENTS(SHELLS), data->is_uefi);
    extras_radio_build(&data->display_managers, dm_expander,
                       DISPLAY_MANAGERS, G_N_ELEMENTS(DISPLAY_MANAGERS), data->is_uefi);
    extras_radio_build(&data->plymouth_themes, plymouth_expander,
                       PLYMOUTH_THEMES, G_N_ELEMENTS(PLYMOUTH_THEMES), data->is_uefi);

    g_signal_connect(data->close_button, "clicked", G_CALLBACK(on_extras_close_clicked), data);
    g_signal_connect(data->save_button,  "clicked", G_CALLBACK(on_extras_save_clicked),  data);
    g_signal_connect(data->window, "close-request", G_CALLBACK(on_extras_close_request), data);

    window_extras_update_language(data);
    return data;
}

WindowExtrasData *window_extras_peek_instance(void)
{
    return g_extras_instance;
}

WindowExtrasData *window_extras_get_instance(void)
{
    if (!g_extras_instance)
        g_extras_instance = window_extras_new();
    return g_extras_instance;
}

void window_extras_show(WindowExtrasData *data, GtkWindow *parent)
{
    if (!data || !data->window) return;

    if (parent)
        gtk_window_set_transient_for(data->window, parent);

    extras_load_from_variables(data);
    gtk_window_present(data->window);
}

static void extras_apply_defaults(GString *content, gpointer user_data)
{
    gboolean is_uefi = extras_is_uefi();
    g_autofree gchar *bootloader = vars_get("BOOTLOADER");
    g_autofree gchar *dm         = vars_get("DISPLAY_MANAGER");
    g_autofree gchar *yay        = vars_get("INSTALL_YAY");
    g_autofree gchar *paru       = vars_get("INSTALL_PARU");
    g_autofree gchar *flatpak    = vars_get("INSTALL_FLATPAK");

    /* Un gestor solo-UEFI guardado de otra sesión no sirve en un equipo BIOS */
    if (!bootloader || !extras_bootloader_available(bootloader, is_uefi))
        vars_upsert_after_with_comment(content, "BOOTLOADER", "grub",
            "DRIVER_BLUETOOTH", BOOTLOADER_COMMENT);
    g_autofree gchar *shell = vars_get("SYSTEM_SHELL");
    if (!shell)
        vars_upsert_after_with_comment(content, "SYSTEM_SHELL", "bash",
            "BOOTLOADER", SHELL_COMMENT);
    if (!dm)
        vars_upsert_after_with_comment(content, "DISPLAY_MANAGER", "auto",
            "SYSTEM_SHELL", DM_COMMENT);
    g_autofree gchar *plymouth = vars_get("PLYMOUTH");
    if (!plymouth)
        vars_upsert_after_with_comment(content, "PLYMOUTH", "none",
            "DISPLAY_MANAGER", PLYMOUTH_COMMENT);
    if (!yay)
        vars_upsert_after_with_comment(content, "INSTALL_YAY", "false",
            "PLYMOUTH", "Herramientas extras");
    if (!paru)
        vars_upsert_after(content, "INSTALL_PARU", "false", "INSTALL_YAY");
    if (!flatpak)
        vars_upsert_after(content, "INSTALL_FLATPAK", "false", "INSTALL_PARU");
}

void window_extras_init_default_variables(void)
{
    vars_update(extras_apply_defaults, NULL);
}

void window_extras_update_language(WindowExtrasData *data)
{
    if (!data) return;

    gtk_button_set_label(data->close_button, i18n_t("Cerrar"));
    gtk_button_set_label(data->save_button,  i18n_t("Guardar"));
    adw_window_title_set_title(data->window_title, i18n_t("Extras"));
    gtk_window_set_title(data->window, i18n_t("Extras"));

    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->bootloaders.expander), i18n_t("Bootloader"));
    adw_preferences_group_set_description(data->boot_group, data->is_uefi
        ? i18n_t("Tu equipo arranca en modo UEFI")
        : i18n_t("Tu equipo arranca en modo BIOS"));
    extras_radio_update_language(&data->bootloaders);

    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->shells.expander),
        i18n_t("Shell del sistema"));
    extras_radio_update_language(&data->shells);

    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->display_managers.expander),
        i18n_t("Gestor de inicio"));
    extras_radio_update_language(&data->display_managers);

    adw_preferences_group_set_title(data->plymouth_group, i18n_t("Animación de arranque"));
    adw_preferences_group_set_description(data->plymouth_group,
        i18n_t("Lo que se ve en pantalla mientras el sistema arranca"));
    adw_preferences_row_set_title(ADW_PREFERENCES_ROW(data->plymouth_themes.expander), "Plymouth");
    extras_radio_update_language(&data->plymouth_themes);

    adw_preferences_group_set_title(data->tools_group, i18n_t("Herramientas"));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(data->yay_switch),
        i18n_t("Ayudante de AUR escrito en Go"));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(data->paru_switch),
        i18n_t("Ayudante de AUR escrito en Rust"));
    adw_action_row_set_subtitle(ADW_ACTION_ROW(data->flatpak_switch),
        i18n_t("Instala Flatpak y agrega Flathub (sin aplicaciones)"));
}
