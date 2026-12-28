#pragma once

#include <adwaita.h>
#include "pe-application.h"

G_BEGIN_DECLS

#define PE_TYPE_WINDOW (pe_window_get_type ())

G_DECLARE_FINAL_TYPE (PeWindow, pe_window, PE, WINDOW, AdwApplicationWindow)

PeWindow *pe_window_new (PeApplication *app);

G_END_DECLS
