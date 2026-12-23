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

#include "config.h"
#include "ephy-screen-keyboard.h"

/**
 * EphyScreenKeyboard:
 *
 * Tells whether an on-screen keyboard is open.
 *
 * No protocol says so to a window. What a window sees is that it becomes much
 * lower and keeps its width, so this follows its size.
 */

/* A keyboard takes a third of a phone held upright, or more */
#define OPEN_FRACTION 0.75

struct _EphyScreenKeyboard {
  GObject parent_instance;

  int width;
  int full_height;
  gboolean open;
};

enum {
  PROP_0,
  PROP_OPEN,
  N_PROPS
};

static GParamSpec *props[N_PROPS];

G_DEFINE_FINAL_TYPE (EphyScreenKeyboard, ephy_screen_keyboard, G_TYPE_OBJECT)

static void
ephy_screen_keyboard_get_property (GObject    *object,
                                   guint       prop_id,
                                   GValue     *value,
                                   GParamSpec *pspec)
{
  EphyScreenKeyboard *self = EPHY_SCREEN_KEYBOARD (object);

  switch (prop_id) {
    case PROP_OPEN:
      g_value_set_boolean (value, self->open);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
  }
}

static void
ephy_screen_keyboard_class_init (EphyScreenKeyboardClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->get_property = ephy_screen_keyboard_get_property;

  props[PROP_OPEN] = g_param_spec_boolean ("open", NULL, NULL,
                                           FALSE,
                                           G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, props);
}

static void
ephy_screen_keyboard_init (EphyScreenKeyboard *self)
{
}

EphyScreenKeyboard *
ephy_screen_keyboard_new (void)
{
  return g_object_new (EPHY_TYPE_SCREEN_KEYBOARD, NULL);
}

/**
 * ephy_screen_keyboard_handle_size:
 * @self: an #EphyScreenKeyboard
 * @width: the new width of the window
 * @height: the new height of the window
 */
void
ephy_screen_keyboard_handle_size (EphyScreenKeyboard *self,
                                  int                 width,
                                  int                 height)
{
  gboolean open;

  g_assert (EPHY_IS_SCREEN_KEYBOARD (self));

  /* Turned, or another window layout: what was full before says nothing */
  if (width != self->width)
    self->full_height = 0;

  self->width = width;
  self->full_height = MAX (self->full_height, height);

  open = height < self->full_height * OPEN_FRACTION;
  if (open == self->open)
    return;

  self->open = open;
  g_object_notify_by_pspec (G_OBJECT (self), props[PROP_OPEN]);
}

gboolean
ephy_screen_keyboard_get_open (EphyScreenKeyboard *self)
{
  g_assert (EPHY_IS_SCREEN_KEYBOARD (self));

  return self->open;
}
