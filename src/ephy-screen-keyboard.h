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

#include <glib-object.h>

G_BEGIN_DECLS

#define EPHY_TYPE_SCREEN_KEYBOARD (ephy_screen_keyboard_get_type ())

G_DECLARE_FINAL_TYPE (EphyScreenKeyboard, ephy_screen_keyboard, EPHY, SCREEN_KEYBOARD, GObject)

EphyScreenKeyboard *ephy_screen_keyboard_new         (void);

void                ephy_screen_keyboard_handle_size (EphyScreenKeyboard *self,
                                                      int                 width,
                                                      int                 height);
gboolean            ephy_screen_keyboard_get_open    (EphyScreenKeyboard *self);

G_END_DECLS
