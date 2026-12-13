# ps5switch

A single PS5 payload that serves a small web page and launches installed titles —
made for consoles that run more than one heavy homebrew app and cannot keep them
loaded at the same time.

Built for the AI titles [PS5LM](https://github.com/cobanov/ps5lm) and
[PS5SD](https://github.com/Darkatek7/PS5SD), but nothing is hard-coded: the app
list is a config file, so it switches between any titles you name.

```
Phone / PC ──► http://<console>:8080 ──► launch title PPSA99575 or PPSA99576
```


## Screenshots

| Phone | Desktop |
| --- | --- |
| <img src="docs/switch-phone.png" width="260" alt="PS5 Switch on a phone"> | <img src="docs/switch-desktop.png" width="520" alt="PS5 Switch on a desktop"> |

## Why

PS5LM and PS5SD each want the console's one GPU memory pool (~11.4 GB), so they
cannot run together; opening one closes the other. Doing that from the console
means being in front of the TV. This payload keeps a tiny HTTP server alive
(payloads survive title changes) and asks the system to launch a title with
`sceLncUtilLaunchApp`, so a switch is one tap from any device on the network.

The page shows which app answers on its port, so you can see what is up before
and after a switch.

## Install

The payload runs on its own — no files on disk, the page is embedded.

**With Payload Manager** (`pldmgr`, port 8084): add this repository under
Sources with the URL of `pldmgr-repository.json`, then install/launch
**PS5 Switch** from the dashboard. It can be added to autoload so it comes back
after each jailbreak.

**Manually:** copy `ps5switch.elf` to the console and run it with elfldr
(TCP 9021) or from Payload Manager's upload dialog. It listens on **8080**.

Then open `http://<console-ip>:8080/` from a phone or PC on the same network
(Tailscale works too).

## Configuration

Optional `/data/ps5switch/apps.conf`, one app per line:

```
id|TITLE_ID|port|probe_path|label|emoji
```

Example — the defaults:

```
llm|PPSA99575|8081|/v1/models|نموذج لغوي|💬
image|PPSA99576|7860|/|نموذج صور|🎨
```

- `id` is what `/switch?target=` takes.
- `port` and `probe_path` are checked on `127.0.0.1` to light the status dot
  (any HTTP answer counts as up).
- Lines starting with `#` are ignored; up to 8 apps.

## HTTP API

| Route | Meaning |
| --- | --- |
| `GET /` | the page |
| `GET /apps` | configured apps as JSON |
| `GET /status` | `{"llm":true,"image":false}` |
| `GET /switch?target=llm` | launch that title |
| `GET /quit` | stop the payload |

`sceLncUtilLaunchApp` returns a negative value even when the launch happens;
the reply carries the raw `rc` and the page waits for `/status` instead of
trusting it.

## Security

There is no authentication: anyone who can reach port 8080 can start the
configured titles. Keep it on your LAN or behind Tailscale/VPN; do not expose it
to the internet.

## Build

Needs [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk):

```sh
PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk ./build.sh
```

Produces `ps5switch.elf` (x86-64 payload, ~110 KB).

## Notes

- Tested on FW 13.60 with Relapse + elfldr; payloads stay alive across title
  switches, which is what makes the status dots meaningful.
- The launcher call follows the pattern used by PS5LM/PS5SD (`launch_app.c`),
  hence GPL-3.0-or-later.
- Name a title ID that is actually installed; launching a missing title fails
  silently at the system level.
