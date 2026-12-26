# Web on a phone

What Atoll changes in GNOME Web 51 for a phone, and why. Measured at 360x780 logical pixels in German, with local pages
made for the test; the pictures are on the `media` branch. A window wider than 600 px keeps upstream's layout.

Upstream already puts the address and the buttons at the bottom of a narrow window. This builds on that.

## What gets in the way

| On a phone I want to | Web 51.3 |
| --- | --- |
| see more of the page while reading | only the buttons go away, at once; the address stays |
| go to the next tab | by way of the overview |
| open the menu | a popover cut off at the right, rows of 32 px with keyboard shortcuts |
| find something in the menu | there are two, one behind the address |
| close a tab | a small button; a swipe takes the tab to another place in the grid |
| take back closing a tab | only in the menu |
| copy a part of a text | a double tap selects a word, but there is no way to select more or less |
| do something with a link or a picture | a small menu at the finger, with what is for the page mixed in |
| see what the search suggests | each line ends in "— DuckDuckGo Search Suggestion", not translated, and is cut off; the text gets into the address with it |
| search in the page | the bar is at the top |
| look at the history | the dialog is 374 px wide and cut off |
| reload the page | only the button; a pull at the top does nothing |
| fill in a field low on the page | the keyboard opens over it, and it comes back only with the first letter; the bars take 118 px of the 490 that are left |
| open what I just downloaded | "Download finished" has no button; the list is a popover cut off at the right |
| go to a site I often visit | the new tab has one narrow column with squashed pictures, and scrolls over empty places |
| install a site as an app | nothing shows that it worked: GNOME Shell refuses to show the new app, and the notification is a quiet one |
| launch or delete a web app | in the list "Delete" is cut off; with 150 % text both buttons are out of the window |
| see whether I can go back | the button is wrong after the bookmarks or the tab overview |

## What changes in a narrow window

| Change | Second way |
| --- | --- |
| The address and the buttons follow the finger out of the window, and come back when the page scrolls up. A line with the host stays | tap the line, Ctrl+L, or change the tab |
| Swipe on the address for the next tab or the one before | the overview, Ctrl+Page Down |
| Both menus in one sheet from the bottom, titled "Main Menu", without the window for keyboard shortcuts. The button in the address shows the part for the page, titled "Site Menu" | F10; Ctrl+? for the shortcuts |
| Text that a finger selects has handles at both ends, and a bar to copy, select all or search, in a field also to cut and paste. A long press selects a word, and the finger may go on from there | a double tap; the menu of a mouse; Ctrl+C |
| A long press on a link, a picture or an empty place of the page opens a sheet, with the address above. What the bar and the main menu have is not in it | the menu of a mouse stays at the pointer |
| "Select Text…" in that sheet shows the text of a link in a text field with handles, to copy all or a part of it | select with the mouse |
| The search in the page is at the bottom, above the address | - |
| Entries that cannot be used now are left out of the sheets | - |
| Swipe a tab in the overview to the side to close it. A finger that rests on it first moves it to another place | the button on the tab, Ctrl+W |
| "Tab closed" with Undo in the overview | "Reopen Closed Tab" in the menu, Ctrl+Shift+T |
| Pull the page down at its top to reload it. Needs a build with Priel (option `priel`) | the button in the address, Ctrl+R |
| With an on-screen keyboard open, the field that was tapped is moved into view and the bars make room: only the line with the host stays, or the address while it is what is typed | tap the line for the address |
| The downloads in a sheet, the newest first. A tap on one opens it | - |
| The buttons in the header bars of the tab overview, the bookmarks and the dialogs, also the one that closes, are 44 px to touch and look as before. Needs a build with Priel | - |
| The most visited sites in two columns without empty places; the buttons on them take a tap up to 10 px beside the icon | - |
| Each web app in the list has its buttons on a line of their own | - |
| The history fits; the button that clears it has only its icon | - |

For wide windows too: "Download finished" has a button that opens the file, a message tells that a web app was installed and launches it, the pictures of narrow pages keep their shape, Back and Forward are right after the bookmarks or the tab overview were closed, and a suggestion is only what is
searched for; the icon tells it from a page.

The sheets for the menus, links and pictures are Priel's `PrielMenuSheet`. Built without Priel, Web shows the popovers
of upstream instead.

The sheets fit at 150 % text size, and the swipe is mirrored for languages that are written from right to left.

## When a pull reloads

A script in a world of its own, out of reach of the page, says for each touch whether it may pull. Priel's view asks
for that when the finger has moved 8 px, and without a yes by then the touch stays with the page: a map that draws
itself never loses its drag. So a page without JavaScript is not reloaded by a pull either. The script says no

- when the page was not at its top when the finger came down, or got there less than 0.3 s before: a flick to the top
  does not reload;
- on something that scrolls by itself, on a canvas, in a frame and in full screen;
- where the page sets `touch-action` without vertical panning, or `overscroll-behavior` to `contain` or `none`;
- when the page handled the touch itself (`preventDefault`);
- with a second finger, or when the page is zoomed in.

A drag that goes sideways first is never a pull. The page keeps its size while it is pulled. If a form was filled in, Web
asks as it does for the button.

## Handles for selected text

WebKitGTK makes clicks out of touches: a double tap selects a word, a long press ends in the menu. It has no handles for
a finger, and no function to move the ends of a selection. So a script does that, in the world that the page cannot see
or change. It says where the ends are and moves them; a widget over the page draws the handles and the bar.

- They look and work as those of GTK in Atoll (`patches/gtk4`): the same size, the handle stays under the finger, an end
  goes past the other one, and at the lower edge or above the keyboard the handles are on top of the line.
- The text stays in the process of the page. Copy and Cut are WebKit's own commands; only the search asks for the text,
  when its button is tapped. Nothing is logged.
- Only a finger brings them. With a mouse or after a key everything is as before.
- Close to an edge a dragged end scrolls the page, or the part of it that the selection started in.
- What stays as it was: a long press on a link, a picture or a button, on text that cannot be selected, and where the
  page handles the touch itself.

## With a keyboard open

No protocol tells a window that an on-screen keyboard is open. Web takes it that one is when the window, on a device
with a touchscreen, gets lower by more than a quarter and keeps its width. So the shell has to make the window lower;
where the keyboard only lies on top, nothing changes.

The address stays an ordinary text field. With the purpose "URL" GNOME Shell shows a fixed American layout, and the
address is also where one searches, with umlauts and spaces.

## Known limits

- With the keyboard open: in a frame of another site the frame is moved into view, not the field in it.
- Whether a page scrolls is asked with a line of JavaScript in a world of its own. Where a part of the page scrolls and
  not the page, the bars stay. Where a page runs without JavaScript, they hide even if it is short.
- "Copy Image" is not in the sheet: WebKit does it from its own menu only, and reading the picture in the browser's
  own process instead would put it at risk. Save the picture, or use a mouse.
- A long press in an empty field shows WebKit's menu at the finger as before: a sheet would close the keyboard.
- In a frame of another site selected text has no handles: a script in there cannot know where in the window it is.
- A field for an email address or a number has none, because it does not tell where its selection is.
- `user-select: none` counts only with the prefix (`-webkit-user-select`), as for a mouse: WebKit does not know the other.
- While the page scrolls, the handles come after the text: in a container 3 px mostly, 6 px at most, at 240 px/s.
- In a line that mixes writing directions, the handles in a field may be off by some characters.
- There is no magnifier as in GTK's own text fields.
- A jerk that moves more than 8 px before the page could answer does not pull. The second one on the same place does:
  the page has let the first through.
- An app that scrolls in one inner element, and a page with `overscroll-behavior`, can only be reloaded with the button.
- While swiping to another tab only the address moves, not the page.
- The address looks pressed while it is swiped.
- The buttons in the address are 34 px high, the ones below it 48 px.
- A tab that is closed in the first 0.45 s of the overview goes away after that, and a swipe in that time does nothing:
  libadwaita would crash, see `PATCHES.md`.
- The overview of libadwaita has no gesture to close a tab, so its thumbnails are found by their CSS name. If a later
  version changes that, the swipe does nothing and the button is still there.
- Held sideways, a phone is 780 px wide and gets the layout for wide windows.
