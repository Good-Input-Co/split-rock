# Check this PC

A Helper that says what works on this computer, part by part, and lets the
person share the result so others can look up the same model before they
install. It works the same on inputOS and on any other system with Shuffle.

## What it checks

| Part | How it is judged |
| --- | --- |
| Graphics, Wi-Fi, Bluetooth, battery, fingerprint reader | By itself: found, with a driver running it, and answering |
| Sound, screen brightness, camera, touch screen, pen, keyboard light, sleep and wake | One question each, asked only where the computer has the part |

A part the computer doesn't have isn't mentioned. A Wi-Fi, graphics or sound
chip with no driver is a problem. A question skipped is not checked, never a
pass. The look runs as the person, reads only, and never asks for a password.

## What is sent

Nothing, until the person taps Send to Good Input and then Send on the page
that shows it all, with the exact text under a fold. What went is that text.

| Field | Holds |
| --- | --- |
| `format` | 1 |
| `token` | A random number, 32 characters, made at the first preview and kept in the person's settings |
| `product`, `version` | `inputos` or `shuffle`, and its version |
| `maker`, `model`, `kind` | As the maker wrote them; laptop, tablet, desktop or computer |
| `system`, `kernel`, `plasma` | Names and versions |
| `chips` | Each graphics, Wi-Fi and sound chip: its id, name and driver |
| `checks` | Each part: `works`, `fails` or `skipped` |

Never a serial number, network address, person's name, file or list of apps:
the look doesn't read them. It goes to `https://goodinput.co/api/pcs` by
`POST`, and never follows a redirect elsewhere. Sending again replaces the
report with the same number. Take my report back sends `DELETE` with the
number and forgets it. A computer with neither inputOS nor Shuffle, or with no
make or model, has nothing to send.

What the service does with reports, and the rules behind each label, are kept
with the service, in the Good Input site.
