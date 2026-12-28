#ifndef PAGE3_H
#define PAGE3_H

#include <gtk/gtk.h>
#include <adwaita.h>
#include "types.h"
#include "disk_manager.h"
#include "window_disk.h"



// Estructura para datos de la página 3
typedef struct _Page3Data {
    AdwCarousel *carousel;
    GtkRevealer *revealer;
    
    // Widget principal de la página
    GtkWidget *main_content;
    
    // AdwNavigationView para navegación interna
    AdwNavigationView *navigation_view;
    
    // Widgets específicos de la página 3 (selección de disco)
    AdwComboRow *disk_combo;
    GtkCheckButton *auto_partition_radio;
    GtkCheckButton *manual_partition_radio;
    GtkButton *refresh_button;
    GtkButton *configure_partitions_button;
    GtkButton *configure_disk_button;

    // Widgets de traducción (página principal de selección)
    AdwStatusPage *status_page;
    AdwPreferencesGroup *group_disco_lista;
    AdwPreferencesGroup *group_opciones;
    AdwActionRow *auto_partition_row;
    AdwActionRow *manual_partition_row;

    // Página del editor de particionado manual (dentro de navigation_view)
    AdwNavigationPage *manual_page;

    // Sub-ventana de configuración del disco
    WindowDiskData *window_disk;

} Page3Data;

// Funciones principales de la página 3
void page3_init(GtkBuilder *builder, AdwCarousel *carousel, GtkRevealer *revealer);
void page3_cleanup(Page3Data *data);

// Funciones de configuración y carga de datos
void page3_setup_widgets(Page3Data *data);
void page3_load_data(Page3Data *data);

// Funciones de navegación y validación
gboolean page3_go_to_next_page(Page3Data *data);
gboolean page3_go_to_previous_page(Page3Data *data);
gboolean page3_is_configuration_valid(void);
gboolean page3_can_continue(void);

// Navigation button functions
void page3_create_navigation_buttons(Page3Data *data);

// Funciones de acceso a datos (para uso externo)
const char* page3_get_selected_disk(void);
DiskMode page3_get_partition_mode(void);

// Funciones de actualización
void page3_refresh_disk_list(void);

// Función para seleccionar automáticamente la opción 0 del disk_combo
void page3_auto_select_disk_option_1(void);

// Función de actualización de idioma
void page3_update_language(void);

// Funciones callback para cambios de disco
void page3_on_disk_changed(const gchar *disk_path);

// Callbacks para señales de widgets
void on_page3_disk_selection_changed(AdwComboRow *combo, GParamSpec *param, gpointer user_data);
void on_page3_partition_mode_changed(GtkCheckButton *button, gpointer user_data);
void on_page3_refresh_clicked(GtkButton *button, gpointer user_data);
void on_page3_configure_partitions_clicked(GtkButton *button, gpointer user_data);
void on_page3_configure_disk_clicked(GtkButton *button, gpointer user_data);


// Navigation callbacks
void on_page3_next_button_clicked(GtkButton *button, gpointer user_data);
void on_page3_back_button_clicked(GtkButton *button, gpointer user_data);



// Funciones para configuración de particiones
void page3_save_partition_mode(const gchar *partition_mode);
void page3_update_next_button_sensitivity(Page3Data *data, gboolean is_manual_mode);
void page3_load_partition_mode(Page3Data *data);
GtkWidget* page3_find_next_button_recursive(GtkWidget *widget);

#endif /* PAGE3_H */