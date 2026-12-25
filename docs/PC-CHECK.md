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
the look doesn't read them. Sending does show Good Input the internet address
it comes from, as with any website; the preview says so, and it is never put
with the report. A kernel the person built, or a computer they put together,
may carry a name they gave it, so the preview gives the kernel its own line.

It goes to `https://goodinput.co/api/pcs` by
`POST`, and never follows a redirect elsewhere. Sending again replaces the
report with the same number. Take my report back sends `DELETE` with the
number and forgets it. A computer with neither inputOS nor Shuffle, or with no
make or model, has nothing to send.

A report that isn't taken is not kept to send later: the card says why beside
its buttons, and stays on what would be sent. Until the site has the service,
it says that Good Input isn't taking reports yet. Where a report went and no
answer came back, it may have arrived, so the card says that and still offers
to take it back. The card never asks the site
first, since nothing goes before Send.

Where the register runs, as on inputOS, each report sent or taken back gets a
line in its record, which What changed shows (`REGISTER.md`). Elsewhere the
Helper alone remembers that a report was sent.

What the service does with reports, and the rules behind each label, are kept
with the service, in the Good Input site.
