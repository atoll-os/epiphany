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

#define EPHY_TYPE_BOTTOM_BARS (ephy_bottom_bars_get_type ())

G_DECLARE_FINAL_TYPE (EphyBottomBars, ephy_bottom_bars, EPHY, BOTTOM_BARS, GtkWidget)

EphyBottomBars *ephy_bottom_bars_new            (void);

void            ephy_bottom_bars_set_header     (EphyBottomBars *self,
                                                 GtkWidget      *header);
void            ephy_bottom_bars_set_action_bar (EphyBottomBars *self,
                                                 GtkWidget      *action_bar);
void            ephy_bottom_bars_set_tab_view   (EphyBottomBars *self,
                                                 AdwTabView     *tab_view);
void            ephy_bottom_bars_set_address    (EphyBottomBars *self,
                                                 const char     *address);

void            ephy_bottom_bars_reveal         (EphyBottomBars *self);
void            ephy_bottom_bars_set_can_hide   (EphyBottomBars *self,
                                                 gboolean        can_hide);
void            ephy_bottom_bars_set_typing     (EphyBottomBars *self,
                                                 gboolean        typing,
                                                 gboolean        show_address);
gboolean        ephy_bottom_bars_get_revealed   (EphyBottomBars *self);

/* The steps of a finger that scrolls the page */
void            ephy_bottom_bars_scroll_by      (EphyBottomBars *self,
                                                 double          dy);
void            ephy_bottom_bars_scroll_end     (EphyBottomBars *self);

/* The steps of a finger that moves the address bar sideways */
void            ephy_bottom_bars_swipe_to       (EphyBottomBars *self,
                                                 double          offset);
void            ephy_bottom_bars_swipe_end      (EphyBottomBars *self,
                                                 gboolean        switch_tab);

G_END_DECLS
