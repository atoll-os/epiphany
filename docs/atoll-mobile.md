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
| do something with a link or a picture | a small menu at the finger, with what is for the page mixed in |
| see what the search suggests | each line ends in "— DuckDuckGo Search Suggestion", not translated, and is cut off; the text gets into the address with it |
| search in the page | the bar is at the top |
| look at the history | the dialog is 374 px wide and cut off |
| see whether I can go back | the button is wrong after the bookmarks or the tab overview |

## What changes in a narrow window

| Change | Second way |
| --- | --- |
| The address and the buttons follow the finger out of the window, and come back when the page scrolls up. A line with the host stays | tap the line, Ctrl+L, or change the tab |
| Swipe on the address for the next tab or the one before | the overview, Ctrl+Page Down |
| Both menus in one sheet from the bottom. The button in the address shows the part for the page | F10 |
| A long press on a link or a picture opens a sheet, with the address above | the menu of a mouse stays at the pointer |
| The search in the page is at the bottom, above the address | - |
| Entries that cannot be used now are left out of the sheets | - |
| Swipe a tab in the overview to the side to close it. A finger that rests on it first moves it to another place | the button on the tab, Ctrl+W |
| "Tab closed" with Undo in the overview | "Reopen Closed Tab" in the menu, Ctrl+Shift+T |
| The history fits; the button that clears it has only its icon | - |

For wide windows too: Back and Forward are right after the bookmarks or the tab overview were closed, and a suggestion is only what is
searched for; the icon tells it from a page.

The sheets fit at 150 % text size, and the swipe is mirrored for languages that are written from right to left.

## Left out for now

Planned next: pull to refresh (Priel, behind the option `priel`).

## Known limits

- Whether a page scrolls is asked with a line of JavaScript in a world of its own. Where a part of the page scrolls and
  not the page, the bars stay. Where a page runs without JavaScript, they hide even if it is short.
- "Copy Image" is not in the sheet: WebKit does it from its own menu only, and reading the picture in the browser's
  own process instead would put it at risk. Save the picture, or use a mouse.
- A long press on text or in a field shows WebKit's menu at the finger as before.
- While swiping to another tab only the address moves, not the page.
- The address looks pressed while it is swiped.
- The buttons in the address are 34 px high, the ones below it 48 px.
- The overview of libadwaita has no gesture to close a tab, so its thumbnails are found by their CSS name. If a later
  version changes that, the swipe does nothing and the button is still there.
- Held sideways, a phone is 780 px wide and gets the layout for wide windows.
