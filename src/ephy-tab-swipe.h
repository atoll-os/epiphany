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

G_BEGIN_DECLS

#define EPHY_TYPE_TAB_SWIPE (ephy_tab_swipe_get_type ())

G_DECLARE_FINAL_TYPE (EphyTabSwipe, ephy_tab_swipe, EPHY, TAB_SWIPE, GtkWidget)

EphyTabSwipe *ephy_tab_swipe_new         (AdwTabOverview *overview);

void          ephy_tab_swipe_set_enabled (EphyTabSwipe   *self,
                                          gboolean        enabled);

gboolean      ephy_tab_swipe_defer_close (EphyTabSwipe   *self,
                                          AdwTabPage     *page);

/* The steps of a finger that moves a tab sideways */
gboolean      ephy_tab_swipe_begin       (EphyTabSwipe   *self,
                                          double          x,
                                          double          y);
void          ephy_tab_swipe_move_to     (EphyTabSwipe   *self,
                                          double          offset);
void          ephy_tab_swipe_end         (EphyTabSwipe   *self,
                                          gboolean        close_tab);

G_END_DECLS
