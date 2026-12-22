#ifndef VARIABLES_UTILS_H
#define VARIABLES_UTILS_H

#include <glib.h>

#define VARIABLES_FILE_PATH "./data/bash/variables.sh"

/* Upsert variable in file content (in-memory).
 * If the variable exists, the line is updated in place.
 * If not found, it is appended at the end. */
void vars_upsert(GString *content, const gchar *name, const gchar *value);

/* Like vars_upsert, but if the variable is not found it is inserted on the
 * line immediately after the line that starts with after_name=.
 * Falls back to appending at the end if after_name is not present either. */
void vars_upsert_after(GString *content, const gchar *name, const gchar *value,
                       const gchar *after_name);

/* Like vars_upsert_after, but when inserting a new variable (not already
 * present) it also prepends "# comment\n" before the variable line.
 * When the variable already exists it is updated in place without touching
 * whatever comment line precedes it. */
void vars_upsert_after_with_comment(GString *content, const gchar *name,
                                    const gchar *value, const gchar *after_name,
                                    const gchar *comment);

/* Remove a variable line from file content (in-memory). */
void vars_remove(GString *content, const gchar *name);

/* Call apply(content, user_data) on a copy of the in-memory text and store
 * the result back in memory.  Always returns TRUE. */
gboolean vars_update(void (*apply)(GString *, gpointer), gpointer user_data);

/* Like vars_upsert_after, but `raw_value` is written verbatim between the
 * double quotes: the caller has already escaped it for bash. */
void vars_upsert_after_raw(GString *content, const gchar *name,
                           const gchar *raw_value, const gchar *after_name);

/* Escape a value so that bash reads it back literally inside "double quotes"
 * (escapes \ " $ and `).  Returns a newly allocated string. */
gchar *vars_escape_value(const gchar *value);

/* Inverse of vars_escape_value.  Returns a newly allocated string. */
gchar *vars_unescape_value(const gchar *escaped);

/* Parse the right-hand side of a NAME=... line: strips surrounding whitespace
 * and, if the value is double-quoted, the quotes and bash escapes.
 * Returns a newly allocated string. */
gchar *vars_parse_value(const gchar *rhs);

/* ---- In-memory state ---------------------------------------------------
 *
 * The contents of variables.sh are kept in memory for the whole session.
 * The file is read once, on first use, and written only by vars_flush().
 * Every function below works on that in-memory state, never on the disk.
 */

/* Read one variable (accepts an optional "export " prefix).
 * Returns a newly allocated string, or NULL if not present. */
gchar *vars_get(const gchar *name);

/* All NAME=value pairs as a GHashTable (gchar* -> gchar*). The table is a
 * read-only snapshot: do not modify it. Free with g_hash_table_unref(). */
GHashTable *vars_load_all(void);

/* Copy of the whole text into *text (newly allocated). Always succeeds;
 * returns TRUE so it can replace g_file_get_contents() in existing code. */
gboolean vars_read_text(gchar **text);

/* Replace the whole text. Despite the historical name this only updates the
 * in-memory state; it never fails and never sets *error. */
gboolean vars_write_file(const gchar *text, GError **error);

/* Write the in-memory state to VARIABLES_FILE_PATH (atomically, mode 0600:
 * it holds passwords in clear text) if it has changed since the last flush.
 * Call it right before anything external reads the file. */
gboolean vars_flush(GError **error);

/* Remove consecutive trailing blank lines, leaving at most one final newline. */
void vars_trim_trailing_newlines(GString *content);

#endif /* VARIABLES_UTILS_H */
