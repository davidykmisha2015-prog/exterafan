<p align="center">
  <img src="Telegram/Resources/art/exterafan/logo_256_no_margin.png" width="128" height="128" alt="exterafan logo">
</p>

<h1 align="center">exterafan</h1>

<p align="center">
  <strong>Unofficial Telegram Desktop client for Linux — made for fun.</strong><br>
  Inspired by <a href="https://github.com/exteraSquad/exteraGram">exteraGram</a>, built on top of <a href="https://github.com/forkgram/tdesktop">Forkgram Desktop</a> and <a href="https://github.com/telegramdesktop/tdesktop">Telegram Desktop</a>.
</p>

---

> **Disclaimer:** `exterafan` is an independent, for-fun community project. It is **not** affiliated with or endorsed by Telegram, exteraSquad / exteraGram, or Forkgram.

## Features

- **KDE Plasma theme sync** — toggle **KDE theme** in *Settings → Chat Settings* to automatically read your active KDE color scheme (`~/.config/kdeglobals` and `color-schemes/*.colors`, including custom Plasma 6 accent colors) and live-update the entire client palette whenever you change themes in System Settings.
- **Vector SVG exterafan badges** — crisp emerald-green SVG **exterafan** logo displayed next to nicknames (profiles, chat list, chat headers, and group messages) for your own account, anyone mentioning `exterafan` in their Bio, or Telegram user IDs listed in `tdata/exterafan_badges.txt` / a remote JSON URL in `tdata/exterafan_badges_url.txt` (toggleable in *Settings → exterafan settings*, enabled by default).
- **Per-chat local desktop notifications** — right-click any user, group, or channel and choose **Send desktop notifications** to receive native OS notifications (Linux `org.freedesktop.Notifications`, Windows, and macOS) on this PC even if the chat is muted in Telegram (nothing enabled by default).
- **Fresh exterafan branding** — custom emerald-green origami icon across Linux desktop menus, docks, tray, window icons, and a matching green login screen.
- **Dedicated `exterafan settings` section** — all Forkgram power-user tweaks (square avatars, custom URI scheme, link replacements, media helpers, etc.) available under *Settings → exterafan settings*.
- **Separate desktop identity** — uses its own app ID (`io.github.exterafan.tdesktop`) and data directory (`~/.local/share/exterafanDesktop`), so it runs cleanly side-by-side with official Telegram Desktop.

## Install on Linux (x86_64)

Download `exterafan-0.1.0-linux-x86_64.tar.xz` from the [Releases](../../releases) page, extract it, and run:

```bash
tar -xf exterafan-0.1.0-linux-x86_64.tar.xz
cd exterafan-0.1.0-linux-x86_64
./install.sh
```

This installs `exterafan` locally into `~/.local/share/exterafan`, adds `~/.local/bin/exterafan`, and registers the desktop launcher + icon without requiring `sudo`.

Or just launch the binary directly without installing:

```bash
./exterafan
```

## Build from source (Linux via Docker)

`exterafan` uses the official Telegram Desktop CentOS Docker environment (`ghcr.io/telegramdesktop/tdesktop/centos_env:latest` with Boost.Regex added) and requires your own `TDESKTOP_API_ID` / `TDESKTOP_API_HASH` from [my.telegram.org](https://my.telegram.org):

```bash
git clone --recursive https://github.com/davidykmisha2015-prog/exterafan.git exterafan-src
cd exterafan-src

docker run --rm \
  -u "$(id -u):$(id -g)" \
  -e CONFIG=MinSizeRel \
  -e TDESKTOP_API_ID=your_api_id \
  -e TDESKTOP_API_HASH=your_api_hash \
  -v "$PWD:/usr/src/tdesktop" \
  exterafan-env:latest \
  bash -c '/usr/src/tdesktop/Telegram/build/docker/centos_env/build.sh \
    -D "TDESKTOP_API_ID=$TDESKTOP_API_ID" \
    -D "TDESKTOP_API_HASH=$TDESKTOP_API_HASH"'
```

The compiled binary lands at `out/MinSizeRel/exterafan`.

For upstream build guides see [Linux](docs/building-linux.md), [Windows](docs/building-win.md), and [macOS](docs/building-mac.md).

## Credits & License

- Built on [Forkgram Desktop](https://github.com/forkgram/tdesktop) (7.5.3) and [Telegram Desktop](https://github.com/telegramdesktop/tdesktop).
- Inspired by [exteraGram](https://github.com/exteraSquad/exteraGram).
- Source code is licensed under **GPLv3 with OpenSSL exception** — see [LICENSE](LICENSE) and [LEGAL](LEGAL).
