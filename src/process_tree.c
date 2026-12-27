#include "process_tree.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Un proceso del árbol */
typedef struct {
    pid_t pid;
    pid_t ppid;
    gboolean stopped;   /* estado «T» en /proc/PID/stat */
    gboolean dead;      /* ya terminó (zombi): ni trabaja ni se puede detener */
    gboolean relay;     /* es «sudo» o «script»: ver is_relay() */
    gboolean skip;      /* en esta pasada no se le envía la señal */
} TreeProcess;

/* Lo que interesa de /proc/PID/stat */
typedef struct {
    pid_t pid;
    pid_t ppid;
    char state;
    gboolean relay;
} ProcStat;

/*
 * «sudo» y «script» no hacen el trabajo: solo pasan a la terminal lo que
 * escribe el proceso que tienen debajo, cada uno con su propio
 * pseudoterminal. Los dos imitan a una shell: cuando su proceso hijo se
 * detiene, guardan el estado de la terminal y se detienen ellos mismos; al
 * reanudarlos lo recuperan y reanudan al hijo.
 *
 * Por eso al pausar NO se les envía la señal: se detiene lo que tienen debajo
 * y ellos se detienen solos, en orden. Si se les detiene a la fuerza no llegan
 * a guardar el estado de la terminal y, al reanudar, el registro sale «en
 * escalera» (cada línea empieza donde acabó la anterior).
 */
static gboolean is_relay(const char *name)
{
    return strcmp(name, "sudo") == 0 || strcmp(name, "script") == 0;
}

/*
 * Lee /proc/PID/stat. El formato es «pid (nombre) estado ppid …» y el nombre
 * puede llevar espacios y paréntesis, así que se busca el ÚLTIMO «)».
 */
static gboolean read_proc_stat(pid_t pid, ProcStat *out)
{
    g_autofree gchar *path = g_strdup_printf("/proc/%d/stat", (int)pid);
    g_autofree gchar *content = NULL;
    if (!g_file_get_contents(path, &content, NULL, NULL))
        return FALSE;   /* el proceso terminó mientras se leía */

    char *start = strchr(content, '(');
    char *end = strrchr(content, ')');
    if (!start || !end || end < start) return FALSE;

    char state = 0;
    int ppid = 0;
    if (sscanf(end + 1, " %c %d", &state, &ppid) != 2)
        return FALSE;

    *end = '\0';     /* deja el nombre suelto: lo que hay entre los paréntesis */
    out->pid = pid;
    out->ppid = ppid;
    out->state = state;
    out->relay = is_relay(start + 1);
    return TRUE;
}

/*
 * Devuelve el proceso «root» y todos sus descendientes, los padres siempre
 * antes que sus hijos. NULL si «root» ya no existe.
 */
static GArray *collect_tree(GPid root)
{
    GArray *all = g_array_new(FALSE, FALSE, sizeof(ProcStat));

    GDir *proc = g_dir_open("/proc", 0, NULL);
    if (proc) {
        const gchar *name;
        while ((name = g_dir_read_name(proc)) != NULL) {
            if (!g_ascii_isdigit(name[0])) continue;
            ProcStat stat;
            if (read_proc_stat((pid_t)atoi(name), &stat))
                g_array_append_val(all, stat);
        }
        g_dir_close(proc);
    }

    GArray *tree = g_array_new(FALSE, FALSE, sizeof(TreeProcess));

    /* Recorrido por niveles: primero root, luego sus hijos, luego los nietos… */
    for (guint i = 0; i < all->len; i++) {
        ProcStat *stat = &g_array_index(all, ProcStat, i);
        if (stat->pid == (pid_t)root) {
            TreeProcess entry = { stat->pid, stat->ppid, stat->state == 'T',
                                  stat->state == 'Z' || stat->state == 'X', stat->relay, FALSE };
            g_array_append_val(tree, entry);
            break;
        }
    }
    for (guint next = 0; next < tree->len; next++) {
        pid_t parent = g_array_index(tree, TreeProcess, next).pid;
        for (guint i = 0; i < all->len; i++) {
            ProcStat *stat = &g_array_index(all, ProcStat, i);
            if (stat->ppid != parent) continue;
            TreeProcess entry = { stat->pid, stat->ppid, stat->state == 'T',
                                  stat->state == 'Z' || stat->state == 'X', stat->relay, FALSE };
            g_array_append_val(tree, entry);
        }
    }

    g_array_unref(all);
    if (tree->len == 0) {
        g_array_unref(tree);
        return NULL;
    }
    return tree;
}

/*
 * Envía la señal a los procesos del árbol que estén (o no) detenidos, según
 * «only_stopped», menos a los marcados con «skip». Los que son de otro usuario
 * (root) se dejan para una sola llamada a «sudo -n kill».
 */
static void signal_tree(GArray *tree, int signo, gboolean only_stopped)
{
    GPtrArray *privileged = g_ptr_array_new_with_free_func(g_free);

    for (guint i = 0; i < tree->len; i++) {
        TreeProcess *process = &g_array_index(tree, TreeProcess, i);
        if (process->stopped != only_stopped) continue;
        if (process->skip) continue;

        if (kill(process->pid, signo) == 0) continue;
        if (errno == EPERM)
            g_ptr_array_add(privileged, g_strdup_printf("%d", (int)process->pid));
        /* ESRCH: el proceso ya terminó; no hay nada que hacer */
    }

    if (privileged->len > 0) {
        GPtrArray *argv = g_ptr_array_new();
        g_ptr_array_add(argv, "sudo");
        g_ptr_array_add(argv, "-n");            /* sin pedir contraseña */
        g_ptr_array_add(argv, "kill");
        g_ptr_array_add(argv, signo == SIGSTOP ? "-STOP" : "-CONT");
        for (guint i = 0; i < privileged->len; i++)
            g_ptr_array_add(argv, g_ptr_array_index(privileged, i));
        g_ptr_array_add(argv, NULL);

        /* Se espera a que termine: son unos milisegundos */
        g_spawn_sync(NULL, (gchar **)argv->pdata, NULL,
                     G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                     NULL, NULL, NULL, NULL, NULL, NULL);
        g_ptr_array_unref(argv);
    }

    g_ptr_array_unref(privileged);
}

static guint count_stopped(GArray *tree)
{
    guint stopped = 0;
    for (guint i = 0; i < tree->len; i++)
        if (g_array_index(tree, TreeProcess, i).stopped) stopped++;
    return stopped;
}

/*
 * Procesos que hacen el trabajo (todos menos sudo y script) y siguen en marcha.
 * Un zombi no cuenta: es un proceso que ya terminó y espera a que su padre,
 * que está detenido, recoja su resultado. No hace nada y no pasa nunca a
 * «detenido»; contarlo haría fallar la pausa cuando en realidad está todo parado.
 */
static guint count_working(GArray *tree)
{
    guint working = 0;
    for (guint i = 0; i < tree->len; i++) {
        TreeProcess *process = &g_array_index(tree, TreeProcess, i);
        if (!process->relay && !process->stopped && !process->dead) working++;
    }
    return working;
}

gboolean process_tree_pause(GPid root, GError **error)
{
    /*
     * Varias pasadas: entre que se lee el árbol y se envían las señales, un
     * proceso puede haber lanzado un hijo nuevo. Como se detiene de padres a
     * hijos, cada pasada deja menos procesos capaces de crear otros.
     */
    for (int pass = 0; pass < 20; pass++) {
        GArray *tree = collect_tree(root);
        if (!tree) {
            g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOENT,
                                "el proceso ya no existe");
            return FALSE;
        }

        gboolean all_stopped = count_working(tree) == 0;
        if (!all_stopped) {
            /* A sudo y a script no se les envía: se detienen solos */
            for (guint i = 0; i < tree->len; i++) {
                TreeProcess *process = &g_array_index(tree, TreeProcess, i);
                process->skip = process->relay || process->dead;
            }
            signal_tree(tree, SIGSTOP, FALSE);
        }
        g_array_unref(tree);

        if (all_stopped) return TRUE;
        g_usleep(20 * 1000);    /* el estado tarda un instante en cambiar */
    }

    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                        "no se pudieron detener todos los procesos");
    return FALSE;
}

/* ¿Tiene «process» algún antepasado detenido dentro del árbol? */
static gboolean has_stopped_ancestor(GArray *tree, const TreeProcess *process)
{
    pid_t parent = process->ppid;
    /* Los padres van siempre antes que los hijos: basta buscar hacia atrás */
    for (gint i = (gint)tree->len - 1; i >= 0; i--) {
        TreeProcess *candidate = &g_array_index(tree, TreeProcess, i);
        if (candidate->pid != parent) continue;
        if (candidate->stopped) return TRUE;
        parent = candidate->ppid;
    }
    return FALSE;
}

guint process_tree_resume(GPid root)
{
    GArray *tree = collect_tree(root);
    if (!tree) return 0;

    guint stopped = count_stopped(tree);
    if (stopped > 0) {
        /*
         * De arriba abajo y un nivel por llamada: solo se reanudan los
         * detenidos que no tienen ningún antepasado detenido.
         *
         * No es por elegancia. «script», al despertar, reanuda él mismo a su
         * proceso hijo, que es «sudo»; y «sudo», cada vez que recibe la orden
         * de continuar, copia el estado de la terminal de fuera a la suya. Si
         * recibe DOS órdenes (la de script y la nuestra), en la segunda copia
         * la terminal de fuera ya está en modo «sin procesar» y el registro
         * sale «en escalera». Reanudando primero solo lo de arriba, script
         * hace su parte; en la llamada siguiente se reanuda lo que él no pudo,
         * y cada proceso recibe la orden una sola vez.
         */
        for (guint i = 0; i < tree->len; i++) {
            TreeProcess *process = &g_array_index(tree, TreeProcess, i);
            process->skip = process->stopped && has_stopped_ancestor(tree, process);
        }
        signal_tree(tree, SIGCONT, TRUE);
    }
    g_array_unref(tree);
    return stopped;
}

guint process_tree_size(GPid root)
{
    GArray *tree = collect_tree(root);
    if (!tree) return 0;
    guint size = tree->len;
    g_array_unref(tree);
    return size;
}
