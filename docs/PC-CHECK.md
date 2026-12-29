# Check this PC

A Helper that says what works on this computer, part by part. You can then share
the result, so other people can look up the same model before they install. It works
the same on inputOS and on any other system with Shuffle.

## What it checks

| Part | How it's checked |
| --- | --- |
| Graphics, Wi-Fi, Bluetooth, battery, fingerprint reader | Automatically: the part is there, has a driver running it, and answers |
| Sound, screen brightness, camera, touch screen, pen, keyboard light, sleep and wake | One question for each, if the computer has that part |

- Parts the computer doesn't have aren't mentioned.
- A Wi-Fi, graphics or sound chip with no driver is a problem.
- A question you skip counts as not checked, never as working.
- The check only reads. It runs as you and never asks for a password.

## What is sent

Nothing is sent until you tap **Send to Good Input**, and then **Send** on a page that
shows everything that goes. The exact text is there under a fold, and only that
text is sent.

| Field | What it holds |
| --- | --- |
| `format` | 1 |
| `token` | A random number, 32 characters long. It's made at the first preview and kept in your settings |
| `product`, `version` | `inputos` or `shuffle`, and its version |
| `maker`, `model`, `kind` | The maker and model as the maker wrote them, and laptop, tablet, desktop or computer |
| `system`, `kernel`, `plasma` | Names and versions |
| `chips` | The ID, name and driver of each graphics, Wi-Fi and sound chip |
| `checks` | For each part: `works`, `fails` or `skipped` |

- It never sends a serial number, network address, person's name, file or list of
  apps, because the check doesn't read them.
- Like any website, Good Input can see the internet address a report comes from. The
  preview says so. The address is never saved with the report.
- A kernel you built, or a computer you put together, may have a name you gave it.
  The preview shows the kernel on its own line so you can check.

## Sending, replacing and taking back

- Reports go to `https://goodinput.co/api/pcs` with `POST`. A redirect to another
  place is never followed.
- Sending again replaces the report that has the same number.
- **Take my report back** sends `DELETE` with the number, then forgets the number.
- A computer with neither inputOS nor Shuffle, or with no make or model, has nothing
  to send.
- If a report isn't accepted, it isn't kept to send later. The card says why and
  still shows what would be sent. Until the website takes reports, the card says so.
- If a report was sent and no answer came back, it may have arrived. The card says
  that, and still offers to take it back.
- The card never contacts the website before you tap Send.

If the register is running, as on inputOS, it notes each report sent or taken back,
and What changed shows it (`REGISTER.md`). On other systems only the Helper
remembers that a report was sent.

What happens to reports on the website, and the rules behind each label, are
documented with the website.
