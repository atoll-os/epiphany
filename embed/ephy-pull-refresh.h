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

#include <adwaita.h>

#include "ephy-web-view.h"

G_BEGIN_DECLS

#define EPHY_TYPE_PULL_REFRESH (ephy_pull_refresh_get_type ())

G_DECLARE_FINAL_TYPE (EphyPullRefresh, ephy_pull_refresh, EPHY, PULL_REFRESH, AdwBin)

GtkWidget *ephy_pull_refresh_new           (EphyWebView     *web_view,
                                            GtkWidget       *child);

EphyWebView *
           ephy_pull_refresh_get_web_view  (EphyPullRefresh *self);

void       ephy_pull_refresh_set_active    (EphyPullRefresh *self,
                                            gboolean         active);

/* What the page reports, and the steps of a touch */
void       ephy_pull_refresh_handle_report (EphyPullRefresh *self,
                                            const char      *report);
gboolean   ephy_pull_refresh_begin_touch   (EphyPullRefresh *self,
                                            gboolean         is_first);

G_END_DECLS
