#include "carousel.h"
#include "config.h"
#include "i18n.h"
#include "page1.h"
#include "page2.h"
#include "page3.h"
#include "page4.h"
#include "page5.h"
#include "page6.h"
#include "page7.h"
#include "page8.h"
#include "page9.h"
#include "page10.h"


#include "config.h"
#include <stdio.h>
#include <stdlib.h>

// Forward declaration for page change callback
static void on_carousel_page_changed_internal(AdwCarousel *carousel, guint page, gpointer user_data);

// Variable global del manager del carousel
static CarouselManager *g_carousel_manager = NULL;

// Usar los nombres de páginas compartidos desde config.h

// Implementación de funciones principales del manager

CarouselManager* carousel_manager_new(void)
{
    CarouselManager *manager = g_malloc0(sizeof(CarouselManager));
    
    manager->current_page = CAROUSEL_FIRST_PAGE;
    manager->total_pages = 0;
    manager->is_initialized = FALSE;
    manager->current_state = ARCRIS_STATE_INITIALIZING;
    
    // Inicializar punteros de datos de páginas
    manager->page1_data = NULL;
    manager->page2_data = NULL;
    manager->page3_data = NULL;
    manager->page4_data = NULL;
    manager->page5_data = NULL;

    
    LOG_INFO("CarouselManager creado");
    return manager;
}

void carousel_manager_init(CarouselManager *manager, GtkBuilder *builder)
{
    if (!manager || !builder) {
        LOG_ERROR("CarouselManager o GtkBuilder son NULL");
        return;
    }
    
    // Obtener widgets del carousel desde el builder principal
    manager->carousel = ADW_CAROUSEL(gtk_builder_get_object(builder, "carousel"));
    manager->revealer = GTK_REVEALER(gtk_builder_get_object(builder, "revealer"));
    manager->back_button = GTK_BUTTON(gtk_builder_get_object(builder, "back_button"));
    manager->next_button = GTK_BUTTON(gtk_builder_get_object(builder, "next_button"));
    
    // Debug del revealer en inicialización
    if (manager->revealer) {
        gboolean initial_reveal = gtk_revealer_get_reveal_child(manager->revealer);
        gboolean initial_visible = gtk_widget_get_visible(GTK_WIDGET(manager->revealer));
        LOG_INFO("Revealer inicializado correctamente - reveal_child: %s, visible: %s", 
                 initial_reveal ? "TRUE" : "FALSE", 
                 initial_visible ? "TRUE" : "FALSE");
    } else {
        LOG_ERROR("Revealer NO se pudo inicializar desde el builder");
    }
    
    if (!manager->carousel || !manager->revealer || !manager->back_button || !manager->next_button) {
        LOG_ERROR("No se pudieron obtener todos los widgets del carousel");
        return;
    }
    
    // Configurar navegación
    carousel_setup_page_navigation(manager);
    
    // Inicializar todas las páginas
    carousel_init_all_pages(manager, builder);
    
    // Actualizar estado
    manager->total_pages = adw_carousel_get_n_pages(manager->carousel);
    manager->current_page = CAROUSEL_FIRST_PAGE;
    manager->is_initialized = TRUE;
    manager->current_state = ARCRIS_STATE_READY;
    
    // Configurar controles de navegación iniciales
    carousel_update_navigation_controls(manager);
    
    // Guardar referencia global
    g_carousel_manager = manager;
    
    LOG_INFO("CarouselManager inicializado con %u páginas", manager->total_pages);
}

void carousel_init_all_pages(CarouselManager *manager, GtkBuilder *builder)
{
    if (!manager || !builder) return;
    
    LOG_INFO("Inicializando todas las páginas del carousel...");
    
    // Inicializar página 1 (Verificación de Internet)
    page1_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 2 (Configuración del Sistema)
    page2_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 3 (Configuración Adicional)
    page3_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 4 (Registro de Usuario)
    page4_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 5 (Personalización)
    page5_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 6 (Sistema)
    page6_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 7 (Resumen)
    page7_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 8 (Instalación con carousel)
    page8_init(builder, manager->carousel, manager->revealer);
    
    // Inicializar página 9 (Finalización)
    page9_init(builder, manager->carousel, manager->revealer);

    // Inicializar página 10 (Error de instalación)
    page10_init(builder, manager->carousel, manager->revealer);

    
    LOG_INFO("Todas las páginas han sido inicializadas");
}

void carousel_setup_page_navigation(CarouselManager *manager)
{
    if (!manager) return;
    
    // Asociar datos del manager a los botones para los callbacks
    g_object_set_data(G_OBJECT(manager->back_button), "carousel_manager", manager);
    g_object_set_data(G_OBJECT(manager->next_button), "carousel_manager", manager);
    
    // Conectar señales de navegación
    g_signal_connect(manager->back_button, "clicked", G_CALLBACK(on_back_button_clicked), manager);
    g_signal_connect(manager->next_button, "clicked", G_CALLBACK(on_next_button_clicked), manager);
    g_signal_connect(manager->carousel, "page-changed", G_CALLBACK(on_carousel_page_changed_internal), manager);
    
    LOG_INFO("Navegación del carousel configurada");
}

// Funciones de navegación

// ── Validación de avance ────────────────────────────────────────────────────
//
// Antes, cada cambio de página volvía a activar "Siguiente" sin preguntar a la
// página de destino. Por eso bastaba con ir a "Anterior" y volver, o pulsar
// "Siguiente" varias veces seguidas, para saltarse el usuario/contraseña o un
// particionado manual sin configurar.

// ¿Permite la página `page` avanzar a la siguiente?
static gboolean carousel_page_allows_next(CarouselManager *manager, guint page)
{
    switch (page) {
        case 2:  // Selección de disco y particionado
            return page3_can_continue();
        case 3:  // Usuario, contraseña y hostname
            return page4_can_continue();
        default:
            // Resto de páginas: se respeta el estado en que la propia página
            // dejó el botón la última vez (activo si aún no se ha visitado).
            if (page < CAROUSEL_NAV_MAX_PAGES && manager->next_state_known[page])
                return manager->next_state[page];
            return TRUE;
    }
}

// Recuerda cómo queda "Siguiente" en la página que se abandona
static void carousel_remember_next_state(CarouselManager *manager)
{
    guint page = manager->current_page;
    if (page >= CAROUSEL_NAV_MAX_PAGES || !manager->next_button) return;

    manager->next_state[page] =
        gtk_widget_get_sensitive(GTK_WIDGET(manager->next_button));
    manager->next_state_known[page] = TRUE;
}

// TRUE mientras el carousel está a medio desplazarse entre dos páginas
static gboolean carousel_is_animating(CarouselManager *manager)
{
    if (!manager->carousel) return FALSE;

    double position = adw_carousel_get_position(manager->carousel);
    double nearest = (double)(guint)(position + 0.5);
    double distance = position - nearest;
    if (distance < 0) distance = -distance;
    return distance > 0.01;
}

void carousel_navigate_to_page(CarouselManager *manager, guint page_index)
{
    if (!manager || !manager->is_initialized) return;
    
    if (page_index >= manager->total_pages) {
        LOG_WARNING("Índice de página inválido: %u (total: %u)", page_index, manager->total_pages);
        return;
    }
    
    GtkWidget *target_page = adw_carousel_get_nth_page(manager->carousel, page_index);
    if (target_page) {
        guint old_page = manager->current_page;
        if (old_page != page_index)
            carousel_remember_next_state(manager);

        // Al salir de la página 4 (índice 3) con «Siguiente» o «Anterior» se
        // guardan los datos de usuario tal como están AHORA. Hay que hacerlo
        // aquí: más abajo current_page ya cambia, y cuando el carrusel avisa
        // del cambio de página ya no se sabe que se venía de la 4.
        if (old_page == 3 && page_index != 3)
            page4_on_leave();
        adw_carousel_scroll_to(manager->carousel, target_page, CAROUSEL_ANIMATION_DURATION);
        manager->current_page = page_index;
        
        arcris_log_page_transition(old_page, page_index);
        
        // Actualizar controles de navegación
        carousel_update_navigation_controls(manager);
    }
}

void carousel_navigate_to_page_type(CarouselManager *manager, CarouselPageType page_type)
{
    if (!manager || !manager->is_initialized) return;
    
    carousel_navigate_to_page(manager, (guint)page_type);
}

void carousel_navigate_next(CarouselManager *manager)
{
    if (!manager || !carousel_can_navigate_next(manager)) return;

    // No avanzar si la página actual no está completa, aunque el botón
    // estuviera activo por error o se pulse Enter.
    if (!carousel_page_allows_next(manager, manager->current_page)) {
        gtk_widget_set_sensitive(GTK_WIDGET(manager->next_button), FALSE);
        return;
    }
    
    carousel_navigate_to_page(manager, arcris_get_next_page(manager->current_page));
}

void carousel_navigate_previous(CarouselManager *manager)
{
    if (!manager || !carousel_can_navigate_previous(manager)) return;
    
    carousel_navigate_to_page(manager, arcris_get_previous_page(manager->current_page));
}

gboolean carousel_can_navigate_next(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return FALSE;
    
    return !arcris_is_last_page(manager->current_page);
}

gboolean carousel_can_navigate_previous(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return FALSE;
    
    return !arcris_is_first_page(manager->current_page);
}

// Funciones de control de la interfaz

void carousel_update_navigation_controls(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return;
    
    gboolean show_controls = FALSE;
    gboolean can_go_back = carousel_can_navigate_previous(manager);
    gboolean can_go_next = carousel_can_navigate_next(manager) &&
                           carousel_page_allows_next(manager, manager->current_page);
    
    // Mostrar controles en todas las páginas excepto la primera, página 7, página 8 (instalación) y página 9 (finalización)
    if (!arcris_is_first_page(manager->current_page) && manager->current_page != 6 && manager->current_page != 7 && manager->current_page != 8 && manager->current_page != 9) {
        show_controls = TRUE;
    }
    
    // Actualizar visibilidad del revealer
    carousel_set_navigation_visible(manager, show_controls);
    
    // Actualizar sensibilidad de los botones
    gtk_widget_set_sensitive(GTK_WIDGET(manager->back_button), can_go_back);
    gtk_widget_set_sensitive(GTK_WIDGET(manager->next_button), can_go_next);

    // Activar next_button con Enter cuando esté visible y habilitado
    GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(manager->next_button));
    if (root && GTK_IS_WINDOW(root)) {
        gtk_window_set_default_widget(GTK_WINDOW(root),
            (show_controls && can_go_next) ? GTK_WIDGET(manager->next_button) : NULL);
    }
    
    DEBUG_PRINT("Controles de navegación actualizados - Página: %u/%u (%s), Visible: %s", 
                manager->current_page + 1, manager->total_pages, 
                arcris_get_page_name(manager->current_page),
                show_controls ? "Sí" : "No");
}

void carousel_set_navigation_visible(CarouselManager *manager, gboolean visible)
{
    if (!manager || !manager->revealer) return;
    
    gtk_revealer_set_reveal_child(manager->revealer, visible);
}

// Funciones de estado
void carousel_set_state(CarouselManager *manager, ArcrisState new_state)
{
    if (!manager) return;
    
    ArcrisState old_state = manager->current_state;
    manager->current_state = new_state;
    
    arcris_log_state_change(old_state, new_state);
}

ArcrisState carousel_get_state(CarouselManager *manager)
{
    if (!manager) return ARCRIS_STATE_ERROR;
    
    return manager->current_state;
}

// Callbacks de navegación (compatibilidad con el código existente)

void on_back_button_clicked(GtkButton *button, gpointer user_data)
{
    CarouselManager *manager = (CarouselManager *)user_data;
    
    if (!manager) {
        // Fallback para compatibilidad con código antiguo
        manager = g_carousel_manager;
    }
    
    if (manager) {
        DEBUG_PRINT("Botón 'Anterior' presionado");
        // Ignorar pulsaciones mientras dura la animación de cambio de página
        if (carousel_is_animating(manager)) return;
        carousel_navigate_previous(manager);
    }
}

void on_next_button_clicked(GtkButton *button, gpointer user_data)
{
    CarouselManager *manager = (CarouselManager *)user_data;
    
    if (!manager) {
        // Fallback para compatibilidad con código antiguo
        manager = g_carousel_manager;
    }
    
    if (manager) {
        DEBUG_PRINT("Botón 'Siguiente' presionado");
        // Ignorar pulsaciones mientras dura la animación de cambio de página:
        // pulsar muy rápido encadenaba varios avances y se saltaban páginas.
        if (carousel_is_animating(manager)) return;
        carousel_navigate_next(manager);
    }
}

void on_carousel_page_changed(AdwCarousel *carousel, guint page, gpointer user_data)
{
    CarouselManager *manager = (CarouselManager *)user_data;
    
    if (!manager) {
        // Fallback para compatibilidad con código antiguo
        manager = g_carousel_manager;
    }
    
    if (manager) {
        manager->current_page = page;
        DEBUG_PRINT("Página del carousel cambiada a: %u (%s)", page, carousel_get_page_name(page));
        
        // Actualizar controles de navegación
        carousel_update_navigation_controls(manager);
    }
}

// Funciones de utilidad

guint carousel_get_current_page(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return 0;
    
    return manager->current_page;
}

guint carousel_get_total_pages(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return 0;
    
    return manager->total_pages;
}

const char* carousel_get_page_name(guint page_index)
{
    return arcris_get_page_name(page_index);
}

CarouselPageType carousel_get_current_page_type(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return PAGE_INTERNET_CHECK;
    
    return (CarouselPageType)manager->current_page;
}

gboolean carousel_is_on_first_page(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return FALSE;
    
    return arcris_is_first_page(manager->current_page);
}

gboolean carousel_is_on_last_page(CarouselManager *manager)
{
    if (!manager || !manager->is_initialized) return FALSE;
    
    return arcris_is_last_page(manager->current_page);
}

// Función de limpieza

void carousel_manager_cleanup(CarouselManager *manager)
{
    if (!manager) return;
    
    LOG_INFO("Limpiando CarouselManager...");
    
    // Detener los temporizadores de las páginas. Las estructuras de las
    // páginas 1-7 viven hasta el final del proceso: sus widgets siguen vivos
    // y con señales conectadas a ellas mientras exista la ventana, así que
    // liberarlas aquí dejaría punteros colgantes.
    page1_stop_internet_monitoring();

    // Limpiar page8 (obtener datos y limpiar)
    Page8Data *page8_data = page8_get_data();
    if (page8_data) {
        page8_cleanup(page8_data);
    }
    
    // Limpiar page9 (maneja sus propios datos globales)
    page9_cleanup();

    
    // Desconectar las señales que apuntan al manager antes de liberarlo:
    // la ventana puede seguir viva unos instantes y emitirlas.
    if (manager->back_button)
        g_signal_handlers_disconnect_by_data(manager->back_button, manager);
    if (manager->next_button)
        g_signal_handlers_disconnect_by_data(manager->next_button, manager);
    if (manager->carousel)
        g_signal_handlers_disconnect_by_data(manager->carousel, manager);

    // Limpiar referencia global
    if (g_carousel_manager == manager) {
        g_carousel_manager = NULL;
    }

    // Limpiar el manager
    g_free(manager);
    
    LOG_INFO("CarouselManager limpiado correctamente");
}

// Callback interno para cambio de página del carousel
static void on_carousel_page_changed_internal(AdwCarousel *carousel, guint page, gpointer user_data)
{
    CarouselManager *manager = (CarouselManager *)user_data;
    if (!manager) return;
    
    // Debug: mostrar total de páginas
    guint total_pages = adw_carousel_get_n_pages(carousel);
    LOG_INFO("=== CAROUSEL DEBUG ===");
    LOG_INFO("Cambio de página del carousel: página %u de %u total", page, total_pages);
    LOG_INFO("Índices: 0=página1, 1=página2, 2=página3, 3=página4, 4=página5, 5=página6, 6=página7");
    
    // Al abandonar la página 4 (índice 3) guardar los datos de usuario
    if (manager->current_page == 3 && page != 3) {
        page4_on_leave();
    }

    // Actualizar página actual en el manager
    manager->current_page = page;
    
    // Llamar a la función específica de page4 cuando se entra en ella (índice 3)
    if (page == 3) {
        page4_on_enter();
    }
    
    // Llamar a la función específica de page6 cuando se entra en ella (índice 5)
    if (page == 5) {
        page6_on_page_shown();
    }
    
    // Llamar a la función específica de page7 cuando se entra en ella (índice 6)
    if (page == 6) {
        page7_on_page_shown();
    } else if (page == 7) {
        // Página 8 (índice 7) - página de instalación
        page8_on_page_shown();
        LOG_INFO("Página 8 (instalación) - revealer permanece oculto");
    } else if (page == 8) {
        // Página 9 (índice 8) - página de finalización
        page9_on_page_shown();
        LOG_INFO("Página 9 (finalización) - revealer permanece oculto");
    } else if (page == 9) {
        // Página 10 (índice 9) - página de error
        page10_on_page_shown();
        LOG_INFO("Página 10 (error) - revealer permanece oculto");
    } else {
        // Mostrar revealer en todas las páginas que NO son página 7, página 8 ni página 9
        if (manager->revealer) {
            gtk_revealer_set_reveal_child(manager->revealer, TRUE);
            LOG_INFO("Revealer mostrado en página %u", page);
        }
    }
    
    // Las páginas ahora manejan su propia lógica de actualización
    
    // También llamar al callback original si existe
    on_carousel_page_changed(carousel, page, user_data);
}

// Función pública para obtener el manager global (para compatibilidad)
CarouselManager* carousel_get_manager(void)
{
    return g_carousel_manager;
}

void carousel_update_button_labels(CarouselManager *manager)
{
    if (!manager) return;

    if (manager->back_button) {
        gtk_button_set_label(manager->back_button,
            i18n_t("Anterior"));
        gtk_widget_set_tooltip_text(GTK_WIDGET(manager->back_button),
            i18n_t("Ir a la página anterior"));
    }
    if (manager->next_button) {
        gtk_button_set_label(manager->next_button,
            i18n_t("Siguiente"));
        gtk_widget_set_tooltip_text(GTK_WIDGET(manager->next_button),
            i18n_t("Ir a la página siguiente"));
    }
}