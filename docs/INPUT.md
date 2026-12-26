# Input

Every tap and key a Helper takes, and what you see happen. Each Helper opens in
an ordinary window, from Search or from one of Core's notices. Search is
Tettegouche, a separate app. The command line is in `DESKTOP.md`.

| Task | Touch | Keyboard |
| --- | --- | --- |
| Open a Helper | Tap it in Search | None yet |
| Act on a Helper | Tap its button | None yet |
| Undo a past change | Tap Undo beside a change on What changed | None yet |
| Put a change back | Tap Put back on a settings row | None yet |
| Scroll | Drag the Helper | None yet |
| Close | Tap Close or Not now, or close the window | The window's own |

## Open a Helper

| Input | What happens |
| --- | --- |
| Tap or click it in Search, or tap or click a notice from Core | The Helper opens in its window and looks first: Check for updates, Health check, What changed, Restore points, Your apps, Install an app, Remove an app, Free up space, Tidy up Downloads, or Add the app store where the computer has none. It changes nothing until you tap its own button, and asks for a password only in the system's own prompt, where one is needed. |

Pressing Enter on a Helper in Search opens it too.

## Act on a Helper

| Input | What happens |
| --- | --- |
| Tap or click its button | The Helper does what it said it would. It first writes in the notebook what it will change, with how to undo it. It shows its progress until it's done. |
| `Tab` to a button or a row you can tap, then `Enter` or `Space` | The same as a tap. A ring shows which button the keys are on. |

## Scroll

| Input | What happens |
| --- | --- |
| Drag the Helper with a finger or on a touchpad | It moves with the finger and carries on as usual. |
| Turn the mouse wheel | Each notch moves it a steady 80 pixels, eased, at Plasma's usual three lines a notch, however the mouse reports a notch. |

## Close

| Input | What happens |
| --- | --- |
| Tap or click Close or Not now, or close the window | The Helper's window closes. While a Helper is changing something, it can't be closed. |

## Undo a past change

| Input | What happens |
| --- | --- |
| Tap or click Undo beside a change, or Undo it, on What changed | Split Rock puts that change back and marks it as undone in `This computer.md`, the notebook's record. |

- If a file has changed since, Split Rock leaves it as it is and puts nothing
  back.
- Before Undo replaces or removes a file, it keeps a copy in the change's own
  folder.
- Undo is there only while nothing else is being changed.

## Put a change back

These are on What changed. Which one a row has depends on what changed.

| Input | What happens |
| --- | --- |
| Tap or click Put back on a settings row | The Helper says what goes back and that you can undo it. Show details has the exact values. |
| Then tap Do it | It sets the values from before and tells the desktop. |
| Or tap Show me how | KDE's page for that setting opens. |
| Or tap Not now | You go back to the list. |
| Tap or click Start it again on a stopped service | The Helper asks first and shows what the service said last. Do it starts it and says whether it's running. A system service needs your password. |
| Tap or click Go back on a Flathub app | The Helper asks first. Do it takes the app back to the version before that update. An app installed for everyone needs your password. |
| Tap or click Open in Settings | KDE's page for that setting opens. |
| Tap or click Copy for help | It copies what changed and what the computer is, to paste where you ask for help. The button says Copied for a moment. |
