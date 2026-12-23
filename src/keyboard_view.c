#include "keyboard_view.h"
#include "config.h"
#include "i18n.h"

#include <adwaita.h>
#include <xkbcommon/xkbcommon.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbregistry.h>
#include <string.h>

/* ==========================================================================
 * Visor de distribuciones de teclado
 * ==========================================================================
 * Tres partes:
 *   1. Geometría: dónde está cada tecla de un teclado PC de 105 teclas (ISO).
 *   2. Modelo: qué símbolos produce cada tecla en una distribución. Se le
 *      pregunta a libxkbcommon, tecla por tecla, con y sin Mayús y AltGr.
 *   3. Dibujo (Cairo + Pango) y ventana: ilumina las teclas pulsadas y muestra
 *      en un campo lo que se escribe, traducido con esa misma distribución.
 *
 * Las referencias (kbd-layout-viewer5 de fcitx5 y gkbd-keyboard-drawing de
 * libgnomekbd) piden la geometría y los símbolos al servidor X, por lo que
 * solo funcionan en X11. Aquí la geometría es una tabla propia y los símbolos
 * vienen de libxkbcommon: funciona igual en X11 y en Wayland.
 * ========================================================================== */

/* ---- 1. Geometría -------------------------------------------------------- */

/* Medidas en "unidades de tecla": una tecla normal mide 1 x 1. */
#define KBD_COLS 22.5
#define KBD_ROWS 6.5

enum {
    KEY_ISO_ENTER = 1 << 0,   /* forma de L invertida, ocupa dos filas        */
    KEY_KEYPAD    = 1 << 1    /* teclado numérico: se rotula con el número     */
};

typedef struct {
    guint16 code;             /* código evdev de Linux (el de XKB es code + 8) */
    float   x, y, w, h;
    guint8  flags;
} KeyGeometry;

/* Columnas de los bloques de la derecha */
#define NAV 15.25f            /* Insert/Inicio/RePág y flechas */
#define PAD 18.5f             /* teclado numérico              */

static const KeyGeometry KEYS[] = {
    /* Fila de funciones */
    {   1,  0.0f, 0.0f, 1, 1, 0 },                                   /* Esc    */
    {  59,  2.0f, 0.0f, 1, 1, 0 }, {  60,  3.0f, 0.0f, 1, 1, 0 },    /* F1 F2  */
    {  61,  4.0f, 0.0f, 1, 1, 0 }, {  62,  5.0f, 0.0f, 1, 1, 0 },    /* F3 F4  */
    {  63,  6.5f, 0.0f, 1, 1, 0 }, {  64,  7.5f, 0.0f, 1, 1, 0 },    /* F5 F6  */
    {  65,  8.5f, 0.0f, 1, 1, 0 }, {  66,  9.5f, 0.0f, 1, 1, 0 },    /* F7 F8  */
    {  67, 11.0f, 0.0f, 1, 1, 0 }, {  68, 12.0f, 0.0f, 1, 1, 0 },    /* F9 F10 */
    {  87, 13.0f, 0.0f, 1, 1, 0 }, {  88, 14.0f, 0.0f, 1, 1, 0 },    /* F11 F12*/
    {  99, NAV,        0.0f, 1, 1, 0 },                              /* ImpPt  */
    {  70, NAV + 1.0f, 0.0f, 1, 1, 0 },                              /* BloqDes*/
    { 119, NAV + 2.0f, 0.0f, 1, 1, 0 },                              /* Pausa  */

    /* Fila de números */
    {  41,  0.0f, 1.5f, 1, 1, 0 },
    {   2,  1.0f, 1.5f, 1, 1, 0 }, {   3,  2.0f, 1.5f, 1, 1, 0 }, {   4,  3.0f, 1.5f, 1, 1, 0 },
    {   5,  4.0f, 1.5f, 1, 1, 0 }, {   6,  5.0f, 1.5f, 1, 1, 0 }, {   7,  6.0f, 1.5f, 1, 1, 0 },
    {   8,  7.0f, 1.5f, 1, 1, 0 }, {   9,  8.0f, 1.5f, 1, 1, 0 }, {  10,  9.0f, 1.5f, 1, 1, 0 },
    {  11, 10.0f, 1.5f, 1, 1, 0 }, {  12, 11.0f, 1.5f, 1, 1, 0 }, {  13, 12.0f, 1.5f, 1, 1, 0 },
    {  14, 13.0f, 1.5f, 2, 1, 0 },                                   /* Retroceso */
    { 110, NAV,        1.5f, 1, 1, 0 }, { 102, NAV + 1.0f, 1.5f, 1, 1, 0 },
    { 104, NAV + 2.0f, 1.5f, 1, 1, 0 },
    {  69, PAD,        1.5f, 1, 1, KEY_KEYPAD }, {  98, PAD + 1.0f, 1.5f, 1, 1, KEY_KEYPAD },
    {  55, PAD + 2.0f, 1.5f, 1, 1, KEY_KEYPAD }, {  74, PAD + 3.0f, 1.5f, 1, 1, KEY_KEYPAD },

    /* Fila QWERTY */
    {  15,  0.0f, 2.5f, 1.5f, 1, 0 },                                /* Tab    */
    {  16,  1.5f, 2.5f, 1, 1, 0 }, {  17,  2.5f, 2.5f, 1, 1, 0 }, {  18,  3.5f, 2.5f, 1, 1, 0 },
    {  19,  4.5f, 2.5f, 1, 1, 0 }, {  20,  5.5f, 2.5f, 1, 1, 0 }, {  21,  6.5f, 2.5f, 1, 1, 0 },
    {  22,  7.5f, 2.5f, 1, 1, 0 }, {  23,  8.5f, 2.5f, 1, 1, 0 }, {  24,  9.5f, 2.5f, 1, 1, 0 },
    {  25, 10.5f, 2.5f, 1, 1, 0 }, {  26, 11.5f, 2.5f, 1, 1, 0 }, {  27, 12.5f, 2.5f, 1, 1, 0 },
    {  28, 13.5f, 2.5f, 1.5f, 2, KEY_ISO_ENTER },                    /* Intro  */
    { 111, NAV,        2.5f, 1, 1, 0 }, { 107, NAV + 1.0f, 2.5f, 1, 1, 0 },
    { 109, NAV + 2.0f, 2.5f, 1, 1, 0 },
    {  71, PAD,        2.5f, 1, 1, KEY_KEYPAD }, {  72, PAD + 1.0f, 2.5f, 1, 1, KEY_KEYPAD },
    {  73, PAD + 2.0f, 2.5f, 1, 1, KEY_KEYPAD }, {  78, PAD + 3.0f, 2.5f, 1, 2, KEY_KEYPAD },

    /* Fila central */
    {  58,  0.0f,  3.5f, 1.75f, 1, 0 },                              /* BloqMayús */
    {  30,  1.75f, 3.5f, 1, 1, 0 }, {  31,  2.75f, 3.5f, 1, 1, 0 }, {  32,  3.75f, 3.5f, 1, 1, 0 },
    {  33,  4.75f, 3.5f, 1, 1, 0 }, {  34,  5.75f, 3.5f, 1, 1, 0 }, {  35,  6.75f, 3.5f, 1, 1, 0 },
    {  36,  7.75f, 3.5f, 1, 1, 0 }, {  37,  8.75f, 3.5f, 1, 1, 0 }, {  38,  9.75f, 3.5f, 1, 1, 0 },
    {  39, 10.75f, 3.5f, 1, 1, 0 }, {  40, 11.75f, 3.5f, 1, 1, 0 }, {  43, 12.75f, 3.5f, 1, 1, 0 },
    {  75, PAD,        3.5f, 1, 1, KEY_KEYPAD }, {  76, PAD + 1.0f, 3.5f, 1, 1, KEY_KEYPAD },
    {  77, PAD + 2.0f, 3.5f, 1, 1, KEY_KEYPAD },

    /* Fila inferior */
    {  42,  0.0f,  4.5f, 1.25f, 1, 0 },                              /* Mayús izq. */
    {  86,  1.25f, 4.5f, 1, 1, 0 },                                  /* tecla < >  */
    {  44,  2.25f, 4.5f, 1, 1, 0 }, {  45,  3.25f, 4.5f, 1, 1, 0 }, {  46,  4.25f, 4.5f, 1, 1, 0 },
    {  47,  5.25f, 4.5f, 1, 1, 0 }, {  48,  6.25f, 4.5f, 1, 1, 0 }, {  49,  7.25f, 4.5f, 1, 1, 0 },
    {  50,  8.25f, 4.5f, 1, 1, 0 }, {  51,  9.25f, 4.5f, 1, 1, 0 }, {  52, 10.25f, 4.5f, 1, 1, 0 },
    {  53, 11.25f, 4.5f, 1, 1, 0 },
    {  54, 12.25f, 4.5f, 2.75f, 1, 0 },                              /* Mayús der. */
    { 103, NAV + 1.0f, 4.5f, 1, 1, 0 },                              /* ↑          */
    {  79, PAD,        4.5f, 1, 1, KEY_KEYPAD }, {  80, PAD + 1.0f, 4.5f, 1, 1, KEY_KEYPAD },
    {  81, PAD + 2.0f, 4.5f, 1, 1, KEY_KEYPAD }, {  96, PAD + 3.0f, 4.5f, 1, 2, KEY_KEYPAD },

    /* Barra espaciadora */
    {  29,  0.0f,  5.5f, 1.25f, 1, 0 }, { 125,  1.25f, 5.5f, 1.25f, 1, 0 },
    {  56,  2.5f,  5.5f, 1.25f, 1, 0 }, {  57,  3.75f, 5.5f, 6.25f, 1, 0 },
    { 100, 10.0f,  5.5f, 1.25f, 1, 0 }, { 126, 11.25f, 5.5f, 1.25f, 1, 0 },
    { 127, 12.5f,  5.5f, 1.25f, 1, 0 }, {  97, 13.75f, 5.5f, 1.25f, 1, 0 },
    { 105, NAV,        5.5f, 1, 1, 0 }, { 108, NAV + 1.0f, 5.5f, 1, 1, 0 },
    { 106, NAV + 2.0f, 5.5f, 1, 1, 0 },
    {  82, PAD,        5.5f, 2, 1, KEY_KEYPAD }, {  83, PAD + 2.0f, 5.5f, 1, 1, KEY_KEYPAD },
};

#define N_KEYS G_N_ELEMENTS(KEYS)

/* ---- 2. Modelo: los símbolos de cada tecla -------------------------------- */

/* Los cuatro símbolos que se muestran por tecla */
enum { LVL_BASE, LVL_SHIFT, LVL_ALTGR, LVL_ALTGR_SHIFT, N_LEVELS };

typedef struct {
    char    *text[N_LEVELS];  /* NULL = nada que mostrar                      */
    gboolean dead[N_LEVELS];  /* tecla muerta (acento que espera una letra)   */
    gboolean named;           /* tecla de función: un solo rótulo ("Ctrl"…)   */
} KeyLabel;

typedef struct {
    KeyLabel labels[N_KEYS];
    char    *title;           /* descripción de la distribución               */
    guint    n_chars;         /* teclas que producen algún carácter           */
    struct xkb_context *context;   /* para traducir lo que se escribe         */
    struct xkb_keymap  *keymap;
} KeyboardModel;

/* Teclas muertas: se muestran con el acento suelto que representan */
static const struct { xkb_keysym_t sym; const char *text; } DEAD_KEYS[] = {
    { XKB_KEY_dead_grave,            "`"  }, { XKB_KEY_dead_acute,       "´" },
    { XKB_KEY_dead_circumflex,       "^"  }, { XKB_KEY_dead_tilde,       "~" },
    { XKB_KEY_dead_perispomeni,      "῀"  }, { XKB_KEY_dead_macron,      "¯" },
    { XKB_KEY_dead_breve,            "˘"  }, { XKB_KEY_dead_abovedot,    "˙" },
    { XKB_KEY_dead_diaeresis,        "¨"  }, { XKB_KEY_dead_abovering,   "˚" },
    { XKB_KEY_dead_doubleacute,      "˝"  }, { XKB_KEY_dead_caron,       "ˇ" },
    { XKB_KEY_dead_cedilla,          "¸"  }, { XKB_KEY_dead_ogonek,      "˛" },
    { XKB_KEY_dead_iota,             "ͺ"  }, { XKB_KEY_dead_voiced_sound, "゛" },
    { XKB_KEY_dead_semivoiced_sound, "゜" }, { XKB_KEY_dead_belowdot,    "◌̣" },
    { XKB_KEY_dead_hook,             "◌̉"  }, { XKB_KEY_dead_horn,        "◌̛" },
    { XKB_KEY_dead_stroke,           "/"  }, { XKB_KEY_dead_abovecomma,  "᾿" },
    { XKB_KEY_dead_psili,            "᾿"  }, { XKB_KEY_dead_abovereversedcomma, "῾" },
    { XKB_KEY_dead_dasia,            "῾"  }, { XKB_KEY_dead_doublegrave, "◌̏" },
    { XKB_KEY_dead_belowring,        "◌̥"  }, { XKB_KEY_dead_belowmacron, "◌̱" },
    { XKB_KEY_dead_belowcircumflex,  "◌̭"  }, { XKB_KEY_dead_belowtilde,  "◌̰" },
    { XKB_KEY_dead_belowbreve,       "◌̮"  }, { XKB_KEY_dead_belowdiaeresis, "◌̤" },
    { XKB_KEY_dead_invertedbreve,    "◌̑"  }, { XKB_KEY_dead_belowcomma,  "◌̦" },
    { XKB_KEY_dead_currency,         "¤"  }, { XKB_KEY_dead_greek,       "µ" },
    { XKB_KEY_dead_lowline,          "_"  }, { XKB_KEY_dead_aboveverticalline, "◌̍" },
    { XKB_KEY_dead_belowverticalline, "◌̩" }, { XKB_KEY_dead_longsolidusoverlay, "◌̸" },
    { XKB_KEY_dead_hamza,            "ء"  },
};

/* Teclas que no escriben nada: su rótulo, como en un teclado de verdad */
static const struct { xkb_keysym_t sym; const char *text; } NAMED_KEYS[] = {
    { XKB_KEY_Escape,     "Esc"       }, { XKB_KEY_Tab,          "Tab"     },
    { XKB_KEY_ISO_Left_Tab, "Tab"     }, { XKB_KEY_BackSpace,    "Backspace" },
    { XKB_KEY_Return,     "Enter"     }, { XKB_KEY_KP_Enter,     "Enter"   },
    { XKB_KEY_Caps_Lock,  "Caps Lock" }, { XKB_KEY_Shift_L,      "Shift"   },
    { XKB_KEY_Shift_R,    "Shift"     }, { XKB_KEY_Control_L,    "Ctrl"    },
    { XKB_KEY_Control_R,  "Ctrl"      }, { XKB_KEY_Alt_L,        "Alt"     },
    { XKB_KEY_Alt_R,      "Alt"       }, { XKB_KEY_Meta_L,       "Meta"    },
    { XKB_KEY_Meta_R,     "Meta"      }, { XKB_KEY_Super_L,      "Super"   },
    { XKB_KEY_Super_R,    "Super"     }, { XKB_KEY_Hyper_L,      "Hyper"   },
    { XKB_KEY_Hyper_R,    "Hyper"     }, { XKB_KEY_ISO_Level3_Shift, "AltGr" },
    { XKB_KEY_ISO_Level5_Shift, "Level5" }, { XKB_KEY_Mode_switch, "Mode"  },
    { XKB_KEY_Multi_key,  "Compose"   }, { XKB_KEY_Menu,         "Menu"    },
    { XKB_KEY_Insert,     "Ins"       }, { XKB_KEY_Delete,       "Del"     },
    { XKB_KEY_Home,       "Home"      }, { XKB_KEY_End,          "End"     },
    { XKB_KEY_Prior,      "PgUp"      }, { XKB_KEY_Next,         "PgDn"    },
    { XKB_KEY_Up,         "↑"         }, { XKB_KEY_Down,         "↓"       },
    { XKB_KEY_Left,       "←"         }, { XKB_KEY_Right,        "→"       },
    { XKB_KEY_Print,      "PrtSc"     }, { XKB_KEY_Sys_Req,      "SysRq"   },
    { XKB_KEY_Scroll_Lock, "ScrLk"    }, { XKB_KEY_Pause,        "Pause"   },
    { XKB_KEY_Break,      "Break"     }, { XKB_KEY_Num_Lock,     "Num"     },
    { XKB_KEY_KP_Home,    "Home"      }, { XKB_KEY_KP_End,       "End"     },
    { XKB_KEY_KP_Prior,   "PgUp"      }, { XKB_KEY_KP_Next,      "PgDn"    },
    { XKB_KEY_KP_Up,      "↑"         }, { XKB_KEY_KP_Down,      "↓"       },
    { XKB_KEY_KP_Left,    "←"         }, { XKB_KEY_KP_Right,     "→"       },
    { XKB_KEY_KP_Insert,  "Ins"       }, { XKB_KEY_KP_Delete,    "Del"     },
    { XKB_KEY_KP_Begin,   ""          },
};

/* Rótulo de un símbolo de teclado. Devuelve una cadena nueva o NULL si no
 * hay nada que mostrar. *dead: es una tecla muerta. *named: no escribe un
 * carácter, es el nombre de una función. */
static char *keysym_label(xkb_keysym_t sym, gboolean *dead, gboolean *named)
{
    char name[64];
    gunichar c;

    *dead = FALSE;
    *named = FALSE;

    if (sym == XKB_KEY_NoSymbol || sym == XKB_KEY_VoidSymbol)
        return NULL;

    for (guint i = 0; i < G_N_ELEMENTS(DEAD_KEYS); i++)
        if (DEAD_KEYS[i].sym == sym) {
            *dead = TRUE;
            return g_strdup(DEAD_KEYS[i].text);
        }

    for (guint i = 0; i < G_N_ELEMENTS(NAMED_KEYS); i++)
        if (NAMED_KEYS[i].sym == sym) {
            *named = TRUE;
            return NAMED_KEYS[i].text[0] ? g_strdup(NAMED_KEYS[i].text) : NULL;
        }

    if (xkb_keysym_get_name(sym, name, sizeof name) <= 0)
        name[0] = '\0';

    /* Tecla muerta que no está en la tabla: un círculo punteado */
    if (g_str_has_prefix(name, "dead_")) {
        *dead = TRUE;
        return g_strdup("◌");
    }

    c = xkb_keysym_to_utf32(sym);
    if (c != 0 && c != 0x7f && !g_unichar_iscntrl(c)) {
        char utf8[8] = { 0 };

        /* Espacios (normal, de no separación, de ancho cero…): tecla en blanco */
        if (g_unichar_isspace(c) || g_unichar_iszerowidth(c))
            return NULL;

        g_unichar_to_utf8(c, utf8);

        /* Un acento combinable no se ve solo: se apoya en un círculo punteado */
        if (g_unichar_ismark(c))
            return g_strconcat("◌", utf8, NULL);

        return g_strdup(utf8);
    }

    /* Cualquier otra función: su nombre XKB, sin prefijos ni guiones bajos */
    if (name[0] == '\0')
        return NULL;

    *named = TRUE;
    {
        const char *shown = name;
        char *label;

        if (g_str_has_prefix(shown, "XF86")) shown += 4;
        if (g_str_has_prefix(shown, "ISO_")) shown += 4;
        if (g_str_has_prefix(shown, "KP_"))  shown += 3;

        label = g_strdup(shown);
        g_strdelimit(label, "_", ' ');
        return label;
    }
}

/* TRUE si `upper` es la mayúscula de `lower` (y no son iguales) */
static gboolean is_upper_of(const char *upper, const char *lower)
{
    g_autofree char *up = NULL;

    if (!upper || !lower || strcmp(upper, lower) == 0)
        return FALSE;

    up = g_utf8_strup(lower, -1);
    return strcmp(up, upper) == 0;
}

static void label_clear_level(KeyLabel *label, int level)
{
    g_clear_pointer(&label->text[level], g_free);
    label->dead[level] = FALSE;
}

/* Rellena los rótulos de una tecla preguntando a XKB qué símbolo da con cada
 * combinación de Mayús y AltGr (lo mismo que hacen las referencias con
 * XkbTranslateKeyCode). */
static void model_fill_key(KeyLabel *label, const KeyGeometry *key,
                           struct xkb_keymap *keymap, struct xkb_state *state,
                           xkb_mod_mask_t shift, xkb_mod_mask_t altgr)
{
    const xkb_mod_mask_t mods[N_LEVELS] = { 0, shift, altgr, shift | altgr };
    xkb_keycode_t keycode = key->code + 8;
    gboolean named[N_LEVELS] = { FALSE };

    for (int l = 0; l < N_LEVELS; l++) {
        xkb_keysym_t sym;

        /* Sin AltGr en esta distribución no hay niveles 3 y 4 */
        if ((l == LVL_ALTGR || l == LVL_ALTGR_SHIFT) && altgr == 0)
            continue;

        xkb_state_update_mask(state, mods[l], 0, 0, 0, 0, 0);
        sym = xkb_state_key_get_one_sym(state, keycode);
        label->text[l] = keysym_label(sym, &label->dead[l], &named[l]);
    }

    /* Teclado numérico: lleva pintado el número, que es el segundo nivel de
     * la tecla (el que da con Bloq Num; Mayús sola no lo cambia). Si no hay
     * número, se queda el nombre de la función. */
    if (key->flags & KEY_KEYPAD) {
        const xkb_keysym_t *syms = NULL;
        int pick;

        label_clear_level(label, LVL_SHIFT);
        if (xkb_keymap_num_levels_for_key(keymap, keycode, 0) > 1 &&
            xkb_keymap_key_get_syms_by_level(keymap, keycode, 0, 1, &syms) > 0)
            label->text[LVL_SHIFT] = keysym_label(syms[0], &label->dead[LVL_SHIFT],
                                                  &named[LVL_SHIFT]);

        pick = (label->text[LVL_SHIFT] && !named[LVL_SHIFT]) ? LVL_SHIFT : LVL_BASE;

        if (pick == LVL_SHIFT) {
            g_free(label->text[LVL_BASE]);
            label->text[LVL_BASE] = g_steal_pointer(&label->text[LVL_SHIFT]);
            named[LVL_BASE] = FALSE;
        }
        label->named = named[LVL_BASE];
        for (int l = LVL_SHIFT; l < N_LEVELS; l++)
            label_clear_level(label, l);
        return;
    }

    /* Tecla de función (Ctrl, F1, Intro…): un único rótulo */
    if (named[LVL_BASE] || label->text[LVL_BASE] == NULL) {
        label->named = named[LVL_BASE];
        for (int l = LVL_SHIFT; l < N_LEVELS; l++)
            label_clear_level(label, l);
        return;
    }

    /* Tecla de carácter: de los otros niveles solo interesan los caracteres */
    for (int l = LVL_SHIFT; l < N_LEVELS; l++)
        if (named[l])
            label_clear_level(label, l);

    /* Un nivel que no existe devuelve lo mismo que el anterior: no repetirlo.
     * (Se compara antes de borrar nada, con los cuatro tal como llegaron.) */
    {
        const char *base = label->text[LVL_BASE];
        const char *sh   = label->text[LVL_SHIFT];
        const char *ag   = label->text[LVL_ALTGR];
        const char *ags  = label->text[LVL_ALTGR_SHIFT];
        gboolean drop_sh  = g_strcmp0(sh, base) == 0;
        gboolean drop_ag  = g_strcmp0(ag, base) == 0;
        gboolean drop_ags = g_strcmp0(ags, sh) == 0 || g_strcmp0(ags, ag) == 0 ||
                            g_strcmp0(ags, base) == 0;

        if (drop_ags) label_clear_level(label, LVL_ALTGR_SHIFT);
        if (drop_ag)  label_clear_level(label, LVL_ALTGR);
        if (drop_sh)  label_clear_level(label, LVL_SHIFT);
    }

    /* Letras: como en las teclas de verdad, solo se pinta la mayúscula */
    if (is_upper_of(label->text[LVL_SHIFT], label->text[LVL_BASE])) {
        g_free(label->text[LVL_BASE]);
        label->text[LVL_BASE] = g_steal_pointer(&label->text[LVL_SHIFT]);
    }
    if (is_upper_of(label->text[LVL_ALTGR_SHIFT], label->text[LVL_ALTGR]))
        label_clear_level(label, LVL_ALTGR_SHIFT);
}

/* Descripción de la distribución ("Spanish (Latin American)") o NULL */
static char *layout_description(const char *layout, const char *variant)
{
    struct rxkb_context *ctx = rxkb_context_new(RXKB_CONTEXT_NO_FLAGS);
    char *description = NULL;

    if (!ctx)
        return NULL;

    if (rxkb_context_parse_default_ruleset(ctx)) {
        for (struct rxkb_layout *l = rxkb_layout_first(ctx); l != NULL; l = rxkb_layout_next(l)) {
            const char *l_variant = rxkb_layout_get_variant(l);

            if (g_strcmp0(rxkb_layout_get_name(l), layout) != 0)
                continue;
            if (g_strcmp0(l_variant ? l_variant : "", variant ? variant : "") != 0)
                continue;

            description = g_strdup(rxkb_layout_get_description(l));
            break;
        }
    }

    rxkb_context_unref(ctx);
    return description;
}

static void model_free(KeyboardModel *model)
{
    if (!model)
        return;

    for (guint i = 0; i < N_KEYS; i++)
        for (int l = 0; l < N_LEVELS; l++)
            g_free(model->labels[i].text[l]);
    g_free(model->title);
    xkb_keymap_unref(model->keymap);
    xkb_context_unref(model->context);
    g_free(model);
}

/* Construye el modelo de una distribución. NULL si XKB no la conoce. */
static KeyboardModel *model_new(const char *layout, const char *variant)
{
    struct xkb_rule_names names = {
        .rules = "evdev", .model = "pc105",
        .layout = layout, .variant = (variant && *variant) ? variant : NULL,
    };
    struct xkb_context *context;
    struct xkb_keymap *keymap;
    struct xkb_state *state;
    KeyboardModel *model;
    xkb_mod_index_t index;
    xkb_mod_mask_t shift = 0, altgr = 0;

    if (!layout || !*layout)
        return NULL;

    context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!context)
        return NULL;

    /* Una distribución inexistente no es un error del programa: sin avisos */
    xkb_context_set_log_level(context, XKB_LOG_LEVEL_CRITICAL);

    keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!keymap) {
        xkb_context_unref(context);
        return NULL;
    }

    state = xkb_state_new(keymap);
    if (!state) {
        xkb_keymap_unref(keymap);
        xkb_context_unref(context);
        return NULL;
    }

    index = xkb_keymap_mod_get_index(keymap, XKB_MOD_NAME_SHIFT);
    if (index != XKB_MOD_INVALID) shift = 1u << index;

    /* AltGr (ISO_Level3_Shift) es Mod5 en xkeyboard-config */
    index = xkb_keymap_mod_get_index(keymap, "Mod5");
    if (index != XKB_MOD_INVALID) altgr = 1u << index;

    model = g_new0(KeyboardModel, 1);
    model->context = context;      /* el modelo se queda con las dos referencias */
    model->keymap = keymap;
    for (guint i = 0; i < N_KEYS; i++) {
        KeyLabel *label = &model->labels[i];

        model_fill_key(label, &KEYS[i], keymap, state, shift, altgr);
        if (!label->named && label->text[LVL_BASE] && !(KEYS[i].flags & KEY_KEYPAD))
            model->n_chars++;
    }

    xkb_state_unref(state);

    model->title = layout_description(layout, variant);
    if (!model->title)
        model->title = (variant && *variant) ? g_strdup_printf("%s (%s)", layout, variant)
                                             : g_strdup(layout);
    return model;
}

/* ---- 3. Dibujo ------------------------------------------------------------ */

typedef struct { double r, g, b; } Rgb;

/* Colores para el tema oscuro del instalador */
static const Rgb COLOR_KEY         = { 0.31, 0.31, 0.34 };  /* tecla de carácter   */
static const Rgb COLOR_KEY_NAMED   = { 0.22, 0.22, 0.25 };  /* tecla de función    */
static const Rgb COLOR_KEY_PRESSED = { 0.21, 0.52, 0.89 };  /* pulsada (azul)      */
static const Rgb COLOR_TEXT        = { 1.00, 1.00, 1.00 };
static const Rgb COLOR_TEXT_DIM    = { 0.75, 0.75, 0.77 };  /* rótulos de función  */
static const Rgb COLOR_ALTGR       = { 0.60, 0.76, 0.95 };  /* símbolos con AltGr  */
static const Rgb COLOR_DEAD        = { 1.00, 0.75, 0.44 };  /* teclas muertas      */
static const Rgb COLOR_LED_ON      = { 0.34, 0.89, 0.54 };
static const Rgb COLOR_LED_OFF     = { 0.40, 0.40, 0.43 };

#define KBD_COLOR_ALTGR_HEX "#99c1f1"
#define KBD_COLOR_DEAD_HEX  "#ffbe6f"
#define KBD_COLOR_PRESS_HEX "#3584e4"

static void set_color(cairo_t *cr, const Rgb *color)
{
    cairo_set_source_rgb(cr, color->r, color->g, color->b);
}

enum { ALIGN_START, ALIGN_CENTER, ALIGN_END };

/* Escribe `text` dentro del rectángulo (x, y, w, h). Si no cabe a lo ancho se
 * reduce la letra (hasta el 60%) y, si aun así no cabe, se recorta con «…». */
static void draw_text(cairo_t *cr, const PangoFontDescription *base_font,
                      const char *text, double size, gboolean bold,
                      double x, double y, double w, double h,
                      int halign, int valign)
{
    PangoLayout *layout;
    PangoFontDescription *font;
    int tw, th;

    if (!text || !*text || w <= 0 || h <= 0)
        return;

    layout = pango_cairo_create_layout(cr);
    font = base_font ? pango_font_description_copy(base_font)
                     : pango_font_description_from_string("Sans");
    pango_font_description_set_weight(font, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, text, -1);
    pango_layout_get_pixel_size(layout, &tw, &th);

    if (tw > w) {
        double smaller = MAX(size * w / tw, size * 0.6);

        pango_font_description_set_absolute_size(font, smaller * PANGO_SCALE);
        pango_layout_set_font_description(layout, font);
        pango_layout_get_pixel_size(layout, &tw, &th);

        if (tw > w) {
            pango_layout_set_width(layout, (int)(w * PANGO_SCALE));
            pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
            pango_layout_get_pixel_size(layout, &tw, &th);
        }
    }

    if (halign == ALIGN_CENTER)   x += (w - tw) / 2.0;
    else if (halign == ALIGN_END) x += w - tw;
    if (valign == ALIGN_CENTER)   y += (h - th) / 2.0;
    else if (valign == ALIGN_END) y += h - th;

    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, layout);

    pango_font_description_free(font);
    g_object_unref(layout);
}

/* Rellena la silueta de una tecla con las esquinas redondeadas. Se traza el
 * contorno encogido y se repasa con un trazo grueso de uniones redondas: así
 * sirve igual para un rectángulo que para la L del Intro. */
static void fill_key_shape(cairo_t *cr, const KeyGeometry *key,
                           double u, double ox, double oy)
{
    double radius = u * 0.10;
    double inset = u * 0.04 + radius;         /* media separación + radio */
    double x = ox + key->x * u, y = oy + key->y * u;
    double w = key->w * u, h = key->h * u;

    cairo_new_path(cr);
    if (key->flags & KEY_ISO_ENTER) {
        double notch = u * 0.25;               /* la parte baja es más estrecha */

        cairo_move_to(cr, x + inset,         y + inset);
        cairo_line_to(cr, x + w - inset,     y + inset);
        cairo_line_to(cr, x + w - inset,     y + h - inset);
        cairo_line_to(cr, x + notch + inset, y + h - inset);
        cairo_line_to(cr, x + notch + inset, y + u - inset);
        cairo_line_to(cr, x + inset,         y + u - inset);
    } else {
        cairo_rectangle(cr, x + inset, y + inset, w - 2 * inset, h - 2 * inset);
    }
    cairo_close_path(cr);

    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(cr, radius * 2);
    cairo_fill_preserve(cr);
    cairo_stroke(cr);
}

static void draw_key(cairo_t *cr, const PangoFontDescription *font,
                     const KeyGeometry *key, const KeyLabel *label,
                     gboolean pressed, double u, double ox, double oy)
{
    double x = ox + key->x * u, y = oy + key->y * u;
    double w = key->w * u, h = key->h * u;
    double pad = u * 0.13;
    double ix, iy, iw, ih;
    const Rgb *fill = pressed ? &COLOR_KEY_PRESSED
                    : (label->named || !label->text[LVL_BASE]) ? &COLOR_KEY_NAMED
                    : &COLOR_KEY;

    set_color(cr, fill);
    fill_key_shape(cr, key, u, ox, oy);

    /* El Intro en L se rotula en su columna derecha, que ocupa las dos filas */
    if (key->flags & KEY_ISO_ENTER) {
        x += u * 0.25;
        w -= u * 0.25;
    }

    ix = x + pad;      iy = y + pad;
    iw = w - 2 * pad;  ih = h - 2 * pad;

    if (!label->text[LVL_BASE])
        return;

    /* Tecla de función: nombre pequeño y centrado */
    if (label->named) {
        set_color(cr, pressed ? &COLOR_TEXT : &COLOR_TEXT_DIM);
        draw_text(cr, font, label->text[LVL_BASE], u * 0.21, FALSE,
                  ix, iy, iw, ih, ALIGN_CENTER, ALIGN_CENTER);
        return;
    }

    /* Un solo carácter (una letra sin AltGr, un número del teclado numérico) */
    if (!label->text[LVL_SHIFT] && !label->text[LVL_ALTGR] && !label->text[LVL_ALTGR_SHIFT]) {
        set_color(cr, (label->dead[LVL_BASE] && !pressed) ? &COLOR_DEAD : &COLOR_TEXT);
        draw_text(cr, font, label->text[LVL_BASE], u * 0.36, FALSE,
                  ix, iy, iw, ih, ALIGN_CENTER, ALIGN_CENTER);
        return;
    }

    /* Varios símbolos, cada uno en su esquina como en las teclas reales:
     *   Mayús         AltGr+Mayús
     *   normal        AltGr                                              */
    {
        double half = iw / 2.0;
        double small = u * 0.25, big = u * 0.32;
        const struct { int level; int halign, valign; } corners[] = {
            { LVL_SHIFT,       ALIGN_START, ALIGN_START },
            { LVL_BASE,        ALIGN_START, ALIGN_END   },
            { LVL_ALTGR_SHIFT, ALIGN_END,   ALIGN_START },
            { LVL_ALTGR,       ALIGN_END,   ALIGN_END   },
        };

        for (guint c = 0; c < G_N_ELEMENTS(corners); c++) {
            int level = corners[c].level;
            int valign = corners[c].valign;
            double size = small;
            const Rgb *color = &COLOR_TEXT;

            if (!label->text[level])
                continue;

            /* Sin símbolo de Mayús (una letra), el principal sube a su sitio */
            if (level == LVL_BASE && !label->text[LVL_SHIFT]) {
                valign = ALIGN_START;
                size = big;
            }

            if (!pressed) {
                if (label->dead[level])
                    color = &COLOR_DEAD;
                else if (level == LVL_ALTGR || level == LVL_ALTGR_SHIFT)
                    color = &COLOR_ALTGR;
            }

            set_color(cr, color);
            draw_text(cr, font, label->text[level], size, FALSE,
                      corners[c].halign == ALIGN_START ? ix : ix + half, iy, half, ih,
                      corners[c].halign, valign);
        }
    }
}

/* Indicadores de Bloq Num, Bloq Mayús y Bloq Despl, sobre el teclado numérico */
static void draw_leds(cairo_t *cr, const PangoFontDescription *font,
                      const gboolean leds[3], double u, double ox, double oy)
{
    static const char *const names[3] = { "Num", "Caps", "Scroll" };
    double x = ox + PAD * u, y = oy;
    double w = 4.0 * u, col = w / 3.0;

    for (int i = 0; i < 3; i++) {
        double cx = x + col * i;

        set_color(cr, &COLOR_TEXT_DIM);
        draw_text(cr, font, names[i], u * 0.19, FALSE,
                  cx, y + u * 0.18, col, u * 0.3, ALIGN_CENTER, ALIGN_CENTER);

        set_color(cr, leds[i] ? &COLOR_LED_ON : &COLOR_LED_OFF);
        cairo_new_path(cr);
        cairo_rectangle(cr, cx + col * 0.3, y + u * 0.62, col * 0.4, u * 0.07);
        cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
        cairo_set_line_width(cr, u * 0.07);
        cairo_fill_preserve(cr);
        cairo_stroke(cr);
    }
}

/* Dibuja el teclado entero, centrado y a la mayor escala que quepa.
 *   pressed  256 posiciones indexadas por código evdev (distinto de 0 = pulsada)
 *   font     letra base (familia); NULL = Sans */
static void keyboard_draw(cairo_t *cr, int width, int height,
                          const KeyboardModel *model, const guint8 *pressed,
                          const gboolean leds[3], const PangoFontDescription *font)
{
    const double margin = 8.0;
    double u = MIN((width - 2 * margin) / KBD_COLS, (height - 2 * margin) / KBD_ROWS);
    double ox, oy;

    if (!model || u <= 4.0)
        return;

    ox = (width - u * KBD_COLS) / 2.0;
    oy = (height - u * KBD_ROWS) / 2.0;

    for (guint i = 0; i < N_KEYS; i++)
        draw_key(cr, font, &KEYS[i], &model->labels[i],
                 pressed && pressed[KEYS[i].code], u, ox, oy);

    draw_leds(cr, font, leds, u, ox, oy);
}

/* ---- Ventana ---------------------------------------------------------------- */

typedef struct {
    KeyboardModel *model;
    GtkWidget     *window;
    GtkWidget     *area;
    GtkWidget     *entry;          /* lo que se va escribiendo                  */
    GString       *typed;
    guint8         pressed[256];
    gboolean       leds[3];

    /* Estado del teclado para traducir pulsaciones a texto con ESTA
     * distribución, sea cual sea la que tenga activa la sesión. */
    struct xkb_state         *state;
    struct xkb_compose_table *compose_table;
    struct xkb_compose_state *compose;      /* teclas muertas; puede ser NULL */
} KeyboardView;

static void view_free(gpointer data)
{
    KeyboardView *view = data;

    if (view->compose)       xkb_compose_state_unref(view->compose);
    if (view->compose_table) xkb_compose_table_unref(view->compose_table);
    if (view->state)         xkb_state_unref(view->state);
    if (view->typed)         g_string_free(view->typed, TRUE);
    model_free(view->model);
    g_free(view);
}

static GdkDevice *view_keyboard(KeyboardView *view)
{
    GdkDisplay *display = gtk_widget_get_display(view->area);
    GdkSeat *seat = display ? gdk_display_get_default_seat(display) : NULL;

    return seat ? gdk_seat_get_keyboard(seat) : NULL;
}

static void view_update_leds(KeyboardView *view)
{
    GdkDevice *keyboard = view_keyboard(view);

    if (!keyboard)
        return;

    view->leds[0] = gdk_device_get_num_lock_state(keyboard);
    view->leds[1] = gdk_device_get_caps_lock_state(keyboard);
    view->leds[2] = gdk_device_get_scroll_lock_state(keyboard);
}

/* Deja el estado como el teclado de verdad: ninguna tecla pulsada y los
 * bloqueos (Bloq Num, Bloq Mayús) tal como están ahora mismo. */
static void view_sync_state(KeyboardView *view)
{
    GdkDevice *keyboard = view_keyboard(view);
    xkb_mod_mask_t locked = 0;
    xkb_mod_index_t index;

    memset(view->pressed, 0, sizeof view->pressed);

    if (keyboard && view->state) {
        index = xkb_keymap_mod_get_index(view->model->keymap, XKB_MOD_NAME_CAPS);
        if (index != XKB_MOD_INVALID && gdk_device_get_caps_lock_state(keyboard))
            locked |= 1u << index;

        index = xkb_keymap_mod_get_index(view->model->keymap, XKB_MOD_NAME_NUM);
        if (index != XKB_MOD_INVALID && gdk_device_get_num_lock_state(keyboard))
            locked |= 1u << index;
    }

    if (view->state)
        xkb_state_update_mask(view->state, 0, 0, locked, 0, 0, 0);
    if (view->compose)
        xkb_compose_state_reset(view->compose);

    view_update_leds(view);
    gtk_widget_queue_draw(view->area);
}

static void view_show_typed(KeyboardView *view)
{
    gtk_editable_set_text(GTK_EDITABLE(view->entry), view->typed->str);
    gtk_editable_set_position(GTK_EDITABLE(view->entry), -1);
}

static void view_append(KeyboardView *view, const char *text)
{
    if (!text || !*text)
        return;

    /* Solo caracteres visibles: Ctrl+letra, Intro, Esc… dan códigos de control */
    for (const char *p = text; *p; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);

        if (c == 0x7f || g_unichar_iscntrl(c))
            continue;
        g_string_append_unichar(view->typed, c);
    }
    view_show_typed(view);
}

static void view_backspace(KeyboardView *view)
{
    if (view->typed->len > 0) {
        const char *last = g_utf8_find_prev_char(view->typed->str,
                                                 view->typed->str + view->typed->len);

        g_string_truncate(view->typed, last ? (gsize)(last - view->typed->str) : 0);
        view_show_typed(view);
    }
}

/* Lo que escribe la tecla `keycode` con el estado actual (Mayús, AltGr,
 * bloqueos y teclas muertas pendientes). */
static void view_type(KeyboardView *view, xkb_keycode_t keycode)
{
    xkb_keysym_t sym = xkb_state_key_get_one_sym(view->state, keycode);
    char buffer[64];

    if (sym == XKB_KEY_BackSpace) {
        /* Con un acento pendiente, Retroceso lo cancela; si no, borra */
        if (view->compose &&
            xkb_compose_state_get_status(view->compose) == XKB_COMPOSE_COMPOSING)
            xkb_compose_state_reset(view->compose);
        else
            view_backspace(view);
        return;
    }

    if (view->compose &&
        xkb_compose_state_feed(view->compose, sym) == XKB_COMPOSE_FEED_ACCEPTED) {
        switch (xkb_compose_state_get_status(view->compose)) {
        case XKB_COMPOSE_COMPOSING:        /* tecla muerta: espera la letra */
            return;
        case XKB_COMPOSE_COMPOSED:         /* acento + letra */
            if (xkb_compose_state_get_utf8(view->compose, buffer, sizeof buffer) > 0)
                view_append(view, buffer);
            xkb_compose_state_reset(view->compose);
            return;
        case XKB_COMPOSE_CANCELLED:        /* combinación que no existe */
            xkb_compose_state_reset(view->compose);
            return;
        case XKB_COMPOSE_NOTHING:
        default:
            break;
        }
    }

    if (xkb_state_key_get_utf8(view->state, keycode, buffer, sizeof buffer) > 0)
        view_append(view, buffer);
}

static void on_area_draw(GtkDrawingArea *area, cairo_t *cr, int width, int height,
                         gpointer user_data)
{
    KeyboardView *view = user_data;
    PangoContext *context = gtk_widget_get_pango_context(GTK_WIDGET(area));

    keyboard_draw(cr, width, height, view->model, view->pressed, view->leds,
                  pango_context_get_font_description(context));
}

/* Mientras el visor está abierto todas las teclas son para él: se iluminan,
 * se escriben en el campo y no hacen nada más (ni Esc cierra la ventana ni
 * Tab mueve el foco), que es lo que se espera al probar un teclado.
 * GDK entrega el código XKB de la tecla, que es el de evdev más 8. */
static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval,
                               guint keycode, GdkModifierType mods, gpointer user_data)
{
    KeyboardView *view = user_data;
    guint code = keycode >= 8 ? keycode - 8 : G_MAXUINT;

    (void)controller; (void)keyval; (void)mods;

    if (code < G_N_ELEMENTS(view->pressed)) {
        /* Primero se escribe con el estado de antes de esta pulsación y luego
         * se actualiza (así Mayús afecta a la tecla siguiente, no a sí misma).
         * Una tecla que se mantiene pulsada repite el carácter, pero el estado
         * solo cambia una vez. */
        view_type(view, keycode);
        if (!view->pressed[code]) {
            view->pressed[code] = 1;
            xkb_state_update_key(view->state, keycode, XKB_KEY_DOWN);
        }
    }

    view_update_leds(view);
    gtk_widget_queue_draw(view->area);
    return GDK_EVENT_STOP;
}

static void on_key_released(GtkEventControllerKey *controller, guint keyval,
                            guint keycode, GdkModifierType mods, gpointer user_data)
{
    KeyboardView *view = user_data;
    guint code = keycode >= 8 ? keycode - 8 : G_MAXUINT;

    (void)controller; (void)keyval; (void)mods;

    if (code < G_N_ELEMENTS(view->pressed) && view->pressed[code]) {
        view->pressed[code] = 0;
        xkb_state_update_key(view->state, keycode, XKB_KEY_UP);
    }

    view_update_leds(view);
    gtk_widget_queue_draw(view->area);
}

/* Al perder o recuperar el foco se pierden pulsaciones y liberaciones: se
 * apagan todas las teclas y se vuelve a leer el estado real del teclado. */
static void on_window_active_changed(GtkWindow *window, GParamSpec *pspec, gpointer user_data)
{
    (void)window; (void)pspec;
    view_sync_state(user_data);
}

static void on_area_map(GtkWidget *area, gpointer user_data)
{
    (void)area;
    view_sync_state(user_data);
}

static void on_clear_clicked(GtkEntry *entry, GtkEntryIconPosition position, gpointer user_data)
{
    KeyboardView *view = user_data;

    (void)entry; (void)position;
    g_string_truncate(view->typed, 0);
    if (view->compose)
        xkb_compose_state_reset(view->compose);
    view_show_typed(view);
}

/* Tabla de composición (acento + letra). Se usa la del idioma del sistema si
 * es UTF-8; si no (LANG=C en un LiveCD, por ejemplo) o si no existe, la de
 * en_US.UTF-8, que es la base de casi todas y trae todos los acentos. */
static void view_setup_compose(KeyboardView *view)
{
    const char *locale = g_getenv("LC_ALL");

    if (!locale || !*locale) locale = g_getenv("LC_CTYPE");
    if (!locale || !*locale) locale = g_getenv("LANG");

    if (locale && (strstr(locale, "UTF-8") || strstr(locale, "utf8")))
        view->compose_table = xkb_compose_table_new_from_locale(
            view->model->context, locale, XKB_COMPOSE_COMPILE_NO_FLAGS);

    if (!view->compose_table)
        view->compose_table = xkb_compose_table_new_from_locale(
            view->model->context, "en_US.UTF-8", XKB_COMPOSE_COMPILE_NO_FLAGS);

    if (view->compose_table)
        view->compose = xkb_compose_state_new(view->compose_table, XKB_COMPOSE_STATE_NO_FLAGS);
}

/* Tamaño inicial de la ventana: hasta 1325 de ancho o el 79% de la pantalla,
 * lo que sea menor; el alto sale de la proporción del teclado más la cabecera,
 * el campo de texto y la leyenda. Se puede agrandar o maximizar a mano. */
static void view_default_size(GtkWidget *parent, int *width, int *height)
{
    GtkNative *native = parent ? gtk_widget_get_native(parent) : NULL;
    GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
    GdkDisplay *display = parent ? gtk_widget_get_display(parent) : gdk_display_get_default();
    GdkMonitor *monitor = (display && surface)
                        ? gdk_display_get_monitor_at_surface(display, surface) : NULL;
    int max_w = 1325, max_h = 900;

    if (monitor) {
        GdkRectangle area;

        gdk_monitor_get_geometry(monitor, &area);
        max_w = MIN(max_w, (int)(area.width * 0.79));
        max_h = (int)(area.height * 0.90);
    }

    *width = max_w;
    *height = MIN(max_h, (int)(max_w * KBD_ROWS / KBD_COLS) + 230);
}

gboolean keyboard_view_present(GtkWidget *parent, const char *layout, const char *variant)
{
    KeyboardModel *model = model_new(layout, variant);
    KeyboardView *view;
    GtkWidget *toolbar_view, *header, *box, *hint, *legend;
    GtkRoot *root = parent ? gtk_widget_get_root(parent) : NULL;
    GtkEventController *keys;
    g_autofree char *legend_markup = NULL;
    int width, height;

    if (!model) {
        LOG_WARNING("Visor de teclado: XKB no conoce la distribución «%s»",
                    layout ? layout : "");
        return FALSE;
    }

    view = g_new0(KeyboardView, 1);
    view->model = model;
    view->typed = g_string_new(NULL);
    view->state = xkb_state_new(model->keymap);
    if (!view->state) {
        view_free(view);
        return FALSE;
    }
    view_setup_compose(view);

    /* Teclado */
    view->area = gtk_drawing_area_new();
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(view->area), 640);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(view->area), 190);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(view->area), on_area_draw, view, NULL);
    gtk_widget_set_hexpand(view->area, TRUE);
    gtk_widget_set_vexpand(view->area, TRUE);
    gtk_widget_set_focusable(view->area, TRUE);
    g_signal_connect(view->area, "map", G_CALLBACK(on_area_map), view);

    /* Campo con lo escrito. No se edita ni toma el foco: lo rellena el visor
     * con lo que daría cada pulsación en esta distribución, que puede no ser
     * la que la sesión tiene activa. */
    view->entry = gtk_entry_new();
    gtk_editable_set_editable(GTK_EDITABLE(view->entry), FALSE);
    gtk_widget_set_focusable(view->entry, FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(view->entry),
        i18n_t("Escribe para probar: aquí aparece el texto con esta distribución"));
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(view->entry), GTK_ENTRY_ICON_SECONDARY,
                                      "edit-clear-symbolic");
    gtk_entry_set_icon_tooltip_text(GTK_ENTRY(view->entry), GTK_ENTRY_ICON_SECONDARY,
                                    i18n_t("Borrar el texto"));
    gtk_widget_add_css_class(view->entry, "title-3");
    gtk_widget_set_margin_start(view->entry, 40);
    gtk_widget_set_margin_end(view->entry, 40);
    g_signal_connect(view->entry, "icon-press", G_CALLBACK(on_clear_clicked), view);

    hint = gtk_label_new(i18n_t("Pulsa cualquier tecla para comprobarla: se ilumina en el dibujo."));
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_label_set_justify(GTK_LABEL(hint), GTK_JUSTIFY_CENTER);

    /* Leyenda de colores */
    legend_markup = g_markup_printf_escaped(
        "<span foreground=\"" KBD_COLOR_ALTGR_HEX "\">■</span> %s      "
        "<span foreground=\"" KBD_COLOR_DEAD_HEX "\">■</span> %s      "
        "<span foreground=\"" KBD_COLOR_PRESS_HEX "\">■</span> %s",
        i18n_t("Con AltGr"), i18n_t("Tecla muerta (acento)"), i18n_t("Tecla pulsada"));
    legend = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(legend), legend_markup);
    gtk_label_set_wrap(GTK_LABEL(legend), TRUE);
    gtk_label_set_justify(GTK_LABEL(legend), GTK_JUSTIFY_CENTER);
    gtk_widget_add_css_class(legend, "dim-label");
    gtk_widget_add_css_class(legend, "caption");

    box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 12);
    gtk_widget_set_margin_end(box, 12);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_box_append(GTK_BOX(box), view->area);
    gtk_box_append(GTK_BOX(box), view->entry);
    gtk_box_append(GTK_BOX(box), hint);
    gtk_box_append(GTK_BOX(box), legend);

    header = adw_header_bar_new();
    adw_header_bar_set_title_widget(ADW_HEADER_BAR(header),
                                    adw_window_title_new(model->title, NULL));

    toolbar_view = adw_toolbar_view_new();
    adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(toolbar_view), header);
    adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(toolbar_view), box);

    /* Ventana propia (no un diálogo dentro del instalador): así puede ser más
     * grande que la ventana del instalador y maximizarse. */
    view->window = adw_window_new();
    gtk_window_set_title(GTK_WINDOW(view->window), model->title);
    adw_window_set_content(ADW_WINDOW(view->window), toolbar_view);
    view_default_size(parent, &width, &height);
    gtk_window_set_default_size(GTK_WINDOW(view->window), width, height);
    if (GTK_IS_WINDOW(root)) {
        gtk_window_set_transient_for(GTK_WINDOW(view->window), GTK_WINDOW(root));
        gtk_window_set_modal(GTK_WINDOW(view->window), TRUE);
    }
    gtk_window_set_focus(GTK_WINDOW(view->window), view->area);

    /* El visor vive lo que viva la ventana */
    g_object_set_data_full(G_OBJECT(view->window), "keyboard-view", view, view_free);

    keys = gtk_event_controller_key_new();
    gtk_event_controller_set_propagation_phase(keys, GTK_PHASE_CAPTURE);
    g_signal_connect(keys, "key-pressed", G_CALLBACK(on_key_pressed), view);
    g_signal_connect(keys, "key-released", G_CALLBACK(on_key_released), view);
    gtk_widget_add_controller(view->window, keys);

    g_signal_connect(view->window, "notify::is-active",
                     G_CALLBACK(on_window_active_changed), view);

    gtk_window_present(GTK_WINDOW(view->window));
    return TRUE;
}
