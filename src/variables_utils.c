#include "variables_utils.h"
#include "config.h"
#include <string.h>
#include <glib/gstdio.h>

/* ------------------------------------------------------------------------
 * Escapado
 * ------------------------------------------------------------------------ */

gchar *vars_escape_value(const gchar *value)
{
    GString *out = g_string_new(NULL);
    if (value) {
        for (const gchar *p = value; *p; p++) {
            if (*p == '\\' || *p == '"' || *p == '$' || *p == '`')
                g_string_append_c(out, '\\');
            g_string_append_c(out, *p);
        }
    }
    return g_string_free(out, FALSE);
}

gchar *vars_unescape_value(const gchar *escaped)
{
    GString *out = g_string_new(NULL);
    if (escaped) {
        for (const gchar *p = escaped; *p; p++) {
            if (*p == '\\' &&
                (p[1] == '\\' || p[1] == '"' || p[1] == '$' || p[1] == '`'))
                p++;
            g_string_append_c(out, *p);
        }
    }
    return g_string_free(out, FALSE);
}

gchar *vars_parse_value(const gchar *rhs)
{
    if (!rhs) return NULL;

    gchar *value = g_strstrip(g_strdup(rhs));
    gsize len = strlen(value);

    if (len >= 2 && value[0] == '"' && value[len - 1] == '"') {
        value[len - 1] = '\0';
        gchar *unescaped = vars_unescape_value(value + 1);
        g_free(value);
        return unescaped;
    }
    return value;
}

/* ------------------------------------------------------------------------
 * Auxiliares internos
 * ------------------------------------------------------------------------ */

/* TRUE si la línea (ignorando espacios iniciales) empieza por "NAME=". */
static gboolean line_sets_var(const gchar *line, const gchar *name, gsize name_len)
{
    while (*line == ' ' || *line == '\t') line++;
    return strncmp(line, name, name_len) == 0 && line[name_len] == '=';
}

static void append_var_line(GString *out, const gchar *name,
                            const gchar *value, gboolean raw)
{
    if (raw) {
        g_string_append_printf(out, "%s=\"%s\"\n", name, value ? value : "");
    } else {
        gchar *escaped = vars_escape_value(value);
        g_string_append_printf(out, "%s=\"%s\"\n", name, escaped);
        g_free(escaped);
    }
}

static void replace_content(GString *content, GString *result)
{
    g_string_assign(content, result->str);
    g_string_free(result, TRUE);
}

/* Núcleo común de todas las variantes de upsert.
 * after_name y comment pueden ser NULL. */
static void upsert_core(GString *content, const gchar *name, const gchar *value,
                        const gchar *after_name, const gchar *comment, gboolean raw)
{
    gchar **lines = g_strsplit(content->str, "\n", -1);
    GString *result = g_string_sized_new(content->len + 64);
    gsize name_len = strlen(name);
    gsize after_len = after_name ? strlen(after_name) : 0;
    gboolean found = FALSE;

    /* ¿Existe ya la variable? Si existe se actualiza en su sitio y el ancla
     * (y el comentario) se ignoran. */
    gboolean exists = FALSE;
    for (int i = 0; lines[i] != NULL && !exists; i++)
        exists = line_sets_var(lines[i], name, name_len);

    for (int i = 0; lines[i] != NULL; i++) {
        /* g_strsplit deja un elemento vacío final si el texto acaba en \n */
        if (lines[i + 1] == NULL && lines[i][0] == '\0')
            break;

        if (line_sets_var(lines[i], name, name_len)) {
            if (!found) {
                append_var_line(result, name, value, raw);
                found = TRUE;
            }
            /* Las repeticiones posteriores se descartan */
            continue;
        }

        g_string_append(result, lines[i]);
        g_string_append_c(result, '\n');

        if (!found && !exists && after_name &&
            line_sets_var(lines[i], after_name, after_len)) {
            if (comment)
                g_string_append_printf(result, "\n# %s\n", comment);
            append_var_line(result, name, value, raw);
            found = TRUE;
        }
    }

    if (!found) {
        if (comment)
            g_string_append_printf(result, "\n# %s\n", comment);
        append_var_line(result, name, value, raw);
    }

    g_strfreev(lines);
    replace_content(content, result);
}

/* ------------------------------------------------------------------------
 * API pública de edición
 * ------------------------------------------------------------------------ */

void vars_upsert(GString *content, const gchar *name, const gchar *value)
{
    upsert_core(content, name, value, NULL, NULL, FALSE);
}

void vars_upsert_after(GString *content, const gchar *name, const gchar *value,
                       const gchar *after_name)
{
    upsert_core(content, name, value, after_name, NULL, FALSE);
}

void vars_upsert_after_raw(GString *content, const gchar *name,
                           const gchar *raw_value, const gchar *after_name)
{
    upsert_core(content, name, raw_value, after_name, NULL, TRUE);
}

void vars_upsert_after_with_comment(GString *content, const gchar *name,
                                    const gchar *value, const gchar *after_name,
                                    const gchar *comment)
{
    upsert_core(content, name, value, after_name, comment, FALSE);
}

void vars_remove(GString *content, const gchar *name)
{
    gchar **lines = g_strsplit(content->str, "\n", -1);
    GString *result = g_string_sized_new(content->len);
    gsize name_len = strlen(name);

    for (int i = 0; lines[i] != NULL; i++) {
        if (lines[i + 1] == NULL && lines[i][0] == '\0')
            break;
        if (line_sets_var(lines[i], name, name_len))
            continue;
        g_string_append(result, lines[i]);
        g_string_append_c(result, '\n');
    }

    g_strfreev(lines);
    replace_content(content, result);
}

void vars_trim_trailing_newlines(GString *content)
{
    /* Quita saltos de línea consecutivos al final, dejando como máximo uno. */
    while (content->len >= 2 &&
           content->str[content->len - 1] == '\n' &&
           content->str[content->len - 2] == '\n') {
        g_string_truncate(content, content->len - 1);
    }
}

/* ------------------------------------------------------------------------
 * Estado en memoria
 * ------------------------------------------------------------------------
 *
 * El contenido de variables.sh vive en memoria durante toda la ejecución:
 *
 *   g_vars_text   texto completo, tal cual se escribirá en disco. Es la
 *                 fuente de verdad: conserva el orden, los comentarios y los
 *                 arrays de varias líneas (PARTITIONS=(...)) que los scripts
 *                 de instalación esperan.
 *   g_vars_index  tabla hash NOMBRE -> valor derivada del texto, para que las
 *                 consultas no tengan que recorrerlo. Se reconstruye solo
 *                 cuando el texto cambia.
 *
 * El archivo se lee una vez (la primera vez que se necesita) y solo se
 * escribe en vars_flush(): justo antes de lanzar la instalación y al cerrar.
 */

static GString    *g_vars_text  = NULL;
static GHashTable *g_vars_index = NULL;
static gboolean    g_vars_dirty = FALSE;

static void vars_ensure_loaded(void)
{
    if (g_vars_text) return;

    gchar *file_content = NULL;
    GError *error = NULL;

    if (g_file_get_contents(VARIABLES_FILE_PATH, &file_content, NULL, &error)) {
        g_vars_text = g_string_new(file_content);
        g_free(file_content);
    } else {
        /* Sin archivo previo se parte de un estado vacío; vars_flush lo creará */
        LOG_INFO("variables.sh no existe todavía (%s); se parte de un estado vacío",
                 error ? error->message : "sin detalle");
        g_clear_error(&error);
        g_vars_text = g_string_new("");
        g_vars_dirty = TRUE;
    }
}

/* Sustituye el texto en memoria. No toca el disco. */
static void vars_set_text(const gchar *text)
{
    vars_ensure_loaded();

    if (strcmp(g_vars_text->str, text) == 0)
        return;

    g_string_assign(g_vars_text, text);
    g_vars_dirty = TRUE;
    g_clear_pointer(&g_vars_index, g_hash_table_unref);
}

static GHashTable *vars_build_index(const gchar *text)
{
    GHashTable *table = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    gchar **lines = g_strsplit(text, "\n", -1);

    for (int i = 0; lines[i] != NULL; i++) {
        const gchar *p = lines[i];
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\0') continue;
        if (g_str_has_prefix(p, "export ")) {
            p += 7;
            while (*p == ' ' || *p == '\t') p++;
        }

        const gchar *eq = strchr(p, '=');
        if (!eq || eq == p) continue;

        /* El nombre debe ser un identificador válido */
        gboolean valid = TRUE;
        for (const gchar *c = p; c < eq && valid; c++)
            valid = g_ascii_isalnum(*c) || *c == '_';
        if (!valid) continue;

        /* La primera definición gana, igual que hacían los lectores antiguos */
        gchar *key = g_strndup(p, eq - p);
        if (g_hash_table_contains(table, key))
            g_free(key);
        else
            g_hash_table_insert(table, key, vars_parse_value(eq + 1));
    }

    g_strfreev(lines);
    return table;
}

static GHashTable *vars_index(void)
{
    vars_ensure_loaded();
    if (!g_vars_index)
        g_vars_index = vars_build_index(g_vars_text->str);
    return g_vars_index;
}

/* ------------------------------------------------------------------------
 * Lectura
 * ------------------------------------------------------------------------ */

GHashTable *vars_load_all(void)
{
    /* Se devuelve una referencia a la tabla actual. Si el estado cambia
     * después, se crea una tabla nueva y esta sigue siendo válida (con los
     * valores que tenía) hasta que quien la pidió la suelte. */
    return g_hash_table_ref(vars_index());
}

gchar *vars_get(const gchar *name)
{
    return g_strdup(g_hash_table_lookup(vars_index(), name));
}

gboolean vars_read_text(gchar **text)
{
    vars_ensure_loaded();
    *text = g_strdup(g_vars_text->str);
    return TRUE;
}

/* ------------------------------------------------------------------------
 * Escritura
 * ------------------------------------------------------------------------ */

gboolean vars_write_file(const gchar *text, GError **error)
{
    (void)error;   /* guardar en memoria no puede fallar */
    vars_set_text(text);
    return TRUE;
}

gboolean vars_update(void (*apply)(GString *, gpointer), gpointer user_data)
{
    vars_ensure_loaded();

    GString *content = g_string_new(g_vars_text->str);

    apply(content, user_data);
    vars_trim_trailing_newlines(content);

    vars_set_text(content->str);
    g_string_free(content, TRUE);
    return TRUE;
}

gboolean vars_flush(GError **error)
{
    vars_ensure_loaded();

    /* Nada que escribir si el disco ya refleja el estado en memoria */
    if (!g_vars_dirty && g_file_test(VARIABLES_FILE_PATH, G_FILE_TEST_EXISTS))
        return TRUE;

    /* 0600: el archivo contiene contraseñas en texto plano */
    if (!g_file_set_contents_full(VARIABLES_FILE_PATH, g_vars_text->str, -1,
                                  G_FILE_SET_CONTENTS_CONSISTENT, 0600, error))
        return FALSE;

    /* El modo anterior solo se aplica al crear el archivo: forzarlo también
     * cuando ya existía con permisos más abiertos. */
    g_chmod(VARIABLES_FILE_PATH, 0600);

    g_vars_dirty = FALSE;
    LOG_INFO("variables.sh escrito en disco");
    return TRUE;
}
