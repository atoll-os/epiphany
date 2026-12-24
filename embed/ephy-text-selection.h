/* -*- Mode: C; tab-width: 2; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/*
 *  Copyright © 2026 The Atoll authors
 *
 *  This file is part of Epiphany.
 *
 *  Epiphany is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Epiphany is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Epiphany.  If not, see <http://www.gnu.org/licenses/>.
 */

#pragma once

#include <gtk/gtk.h>

#include "ephy-web-view.h"

G_BEGIN_DECLS

#define EPHY_TYPE_TEXT_SELECTION (ephy_text_selection_get_type ())

G_DECLARE_FINAL_TYPE (EphyTextSelection, ephy_text_selection, EPHY, TEXT_SELECTION, GtkWidget)

GtkWidget *ephy_text_selection_new           (EphyWebView       *web_view);

/* What the page says about its selection, and what it was made with */
void       ephy_text_selection_handle_report (EphyTextSelection *self,
                                              JSCValue          *report);
void       ephy_text_selection_set_by_touch  (EphyTextSelection *self,
                                              gboolean           by_touch);

G_END_DECLS
