#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

#define PE_TYPE_APPLICATION (pe_application_get_type ())

G_DECLARE_FINAL_TYPE (PeApplication, pe_application, PE, APPLICATION, AdwApplication)

PeApplication *pe_application_new (void);

G_END_DECLS
