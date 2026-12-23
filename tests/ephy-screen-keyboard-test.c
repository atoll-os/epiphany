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

typedef struct {
  EphyScreenKeyboard *keyboard;
  int changes;
} Fixture;

static void
notify_cb (Fixture *fixture)
{
  fixture->changes++;
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  fixture->keyboard = ephy_screen_keyboard_new ();
  g_signal_connect_swapped (fixture->keyboard, "notify::open", G_CALLBACK (notify_cb), fixture);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  g_object_unref (fixture->keyboard);
}

static void
check (Fixture  *fixture,
       int       width,
       int       height,
       gboolean  open,
       int       changes)
{
  ephy_screen_keyboard_handle_size (fixture->keyboard, width, height);
  g_assert_cmpint (ephy_screen_keyboard_get_open (fixture->keyboard), ==, open);
  g_assert_cmpint (fixture->changes, ==, changes);
}

static void
test_open_close (Fixture       *fixture,
                 gconstpointer  data)
{
  check (fixture, 360, 780, FALSE, 0);
  /* It slides in */
  check (fixture, 360, 700, FALSE, 0);
  check (fixture, 360, 560, TRUE, 1);
  check (fixture, 360, 490, TRUE, 1);
  check (fixture, 360, 780, FALSE, 2);
}

static void
test_turned (Fixture       *fixture,
             gconstpointer  data)
{
  check (fixture, 360, 780, FALSE, 0);
  check (fixture, 780, 360, FALSE, 0);
  check (fixture, 780, 180, TRUE, 1);
  check (fixture, 360, 780, FALSE, 2);
}

static void
test_small_change (Fixture       *fixture,
                   gconstpointer  data)
{
  /* Another bar of the shell, or a window that starts small and grows */
  check (fixture, 360, 500, FALSE, 0);
  check (fixture, 360, 780, FALSE, 0);
  check (fixture, 360, 730, FALSE, 0);
  /* The full height is the largest one, not the first */
  check (fixture, 360, 560, TRUE, 1);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add ("/src/ephy-screen-keyboard/open-close", Fixture, NULL, set_up, test_open_close, tear_down);
  g_test_add ("/src/ephy-screen-keyboard/turned", Fixture, NULL, set_up, test_turned, tear_down);
  g_test_add ("/src/ephy-screen-keyboard/small-change", Fixture, NULL, set_up, test_small_change, tear_down);

  return g_test_run ();
}
