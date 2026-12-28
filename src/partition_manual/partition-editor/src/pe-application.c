#include "pe-application.h"
#include "pe-window.h"

struct _PeApplication
{
  AdwApplication parent_instance;
};

G_DEFINE_FINAL_TYPE (PeApplication, pe_application, ADW_TYPE_APPLICATION)

static void
pe_application_startup (GApplication *app)
{
  GtkCssProvider *provider;

  G_APPLICATION_CLASS (pe_application_parent_class)->startup (app);

  provider = gtk_css_provider_new ();
  gtk_css_provider_load_from_resource (provider,
                                       "/org/example/partitioneditor/style.css");
  gtk_style_context_add_provider_for_display (gdk_display_get_default (),
                                              GTK_STYLE_PROVIDER (provider),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref (provider);
}

static void
pe_application_activate (GApplication *app)
{
  GtkWindow *window;

  window = gtk_application_get_active_window (GTK_APPLICATION (app));

  if (window == NULL)
    window = GTK_WINDOW (pe_window_new (PE_APPLICATION (app)));

  gtk_window_present (window);
}

static void
pe_application_class_init (PeApplicationClass *klass)
{
  GApplicationClass *app_class = G_APPLICATION_CLASS (klass);

  app_class->startup  = pe_application_startup;
  app_class->activate = pe_application_activate;
}

static void
pe_application_init (PeApplication *self)
{
}

PeApplication *
pe_application_new (void)
{
  return g_object_new (PE_TYPE_APPLICATION,
                       "application-id", "org.example.PartitionEditor",
                       "flags", G_APPLICATION_DEFAULT_FLAGS,
                       NULL);
}
