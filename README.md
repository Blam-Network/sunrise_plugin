# Halo Sunrise Plugin 3

Sunrise is a Dashlaunch plugin that brings back online matchmaking for Halo on the Xbox 360. It points the games at [Blam Network](https://github.com/Blam-Network)'s replacement servers. It also patches pre-release builds so they can join matchmaking alongside the retail game.

Sunrise 3 is a rewrite, not a fork, of craftycodie's original [Sunrise plugin](https://github.com/craftycodie/Sunrise-Plugin).

## Features

- **Server redirect**: the games' title server lookup returns Blam Network (`xbl.lsp.blam.network` by default). The domain is set in the ini file.
- **Retail players**: Halo 3 and Halo: Reach can start matchmaking with players who are offline or lack map packs, and host migration is turned off until map and game variants have downloaded.
- **Pre-release builds**: alphas, betas and internal builds report themselves as the retail game, so they share playlists, stats and profile settings with it.
- **Stats**: a failed leaderboard read returns no stats instead of leaving matchmaking stuck on "stats query failed".
- **Cache clearing**: the cache partitions are formatted when Halo starts, which avoids crashes when you switch between builds.
- **Event logging**: some Halo builds write their event log to the debug output.
- **Extras**: custom maps on Halo 3, release maps on the Halo 3 Epsilon build, and an insecure-sockets patch for development kits.
- **Safety checks**: each game executable is identified by its timestamp before anything is patched. The plugin unloads itself if the disc tray is open when it starts, and it can be unloaded with tools.

## Supported games

The plugin patches only the builds below. Other builds of these games get the server redirect only.

| Game | Builds |
| --- | --- |
| Halo 3 | Retail (title update 2), Epsilon (20 Aug 2007), 11637 cache release, 11729 main, beta (1 May and 15 May 2007), delta (08117, 08172, cache_test, cache profile), first playtest, Pimps at Sea alpha |
| Halo 3: ODST | Retail |
| Halo: Reach | Retail (title update 0 and 1), 11860 cache release internal, 11860 cache test, private alpha, private beta and its title update, public beta |
| Destiny | Pre-release build (experimental) |

## Installing

1. You need an Xbox 360 that runs Dashlaunch (RGH, JTAG, or a development kit).
2. Copy `Sunrise3.xex` to the console, for example to `Hdd:\Plugins\`.
3. Add it to Dashlaunch's `launch.ini` as a plugin, for example `plugin1 = Hdd:\Plugins\Sunrise3.xex`.
4. Restart the console. A notification appears when you start a supported game.

## Settings

The plugin creates `Sunrise3.ini` next to `Sunrise3.xex` the first time a game starts. It reads the file again each time a game starts.

| Section | Key | Default | Effect |
| --- | --- | --- | --- |
| `OPTIONS` | `DisableXNotify` | `false` | Hides the "Sunrise Initialized" notification. |
| `OPTIONS` | `EnableDevkitSockpatch` | `false` | Experimental. Allows insecure sockets on development kits. |
| `OPTIONS` | `AutoUpdate` | `true` | Release builds only. Installs new Sunrise releases from GitHub at boot (see [Automatic updates](#automatic-updates)). |
| `HALO_OPTIONS` | `AllowRetailPlayers` | `true` | Allows matchmaking with retail players. |
| `HALO_OPTIONS` | `BlamNetDomain` | `xbl.lsp.blam.network` | The server domain the games connect to. |
| `HALO_OPTIONS` | `ClearCacheOnLaunch` | `true` | Formats the cache partitions when Halo starts. |
| `HALO_OPTIONS` | `LogEventsToStdout` | `true` | Writes Halo's event log to the debug output, on the builds that support it. Costs a little performance. |

## Automatic updates

Builds of the `release` branch update themselves. A few seconds after the console is online, the plugin checks the [latest GitHub release](https://github.com/Blam-Network/sunrise_plugin/releases/latest). If it is a newer `release` build, the plugin downloads it, replaces its own `Sunrise3.xex`, and restarts the console into it. On the dashboard the restart follows a short notification. During a game the plugin waits until you leave the game, so it never restarts mid-game. The previous version stays next to the new one as `Sunrise3.xex.old`.

A restart is needed because the running plugin cannot unload itself: its hooks into the system and the running title cannot be undone safely.

- The download goes straight to GitHub over HTTPS. The console's own TLS is too old for GitHub, so the plugin carries its own TLS 1.2 client ([BearSSL](https://bearssl.org/)). It checks GitHub's certificate against the Let's Encrypt roots built into the plugin, and the file against the SHA-256 digest GitHub publishes for it.
- Builds from other branches, pull requests, local builds and XDK builds never update.
- Set `AutoUpdate = false` in `Sunrise3.ini` to turn it off.
- The plugin swaps the new file in by renames. If the running file cannot be renamed, the plugin copies it to `Sunrise3.xex.old` and overwrites it in place. If the update cannot be installed at all, nothing restarts and the next boot tries again.
- Homebrew dashboards such as Aurora count as games: the restart waits until you reach the Xbox dashboard, or the update applies at your next boot.

## Building

There are two builds. Both produce `Sunrise3.xex`.

### Xenon Forge (no XDK)

This build uses [Xenon Forge](https://github.com/landaire/xenon-forge), an open-source Xbox 360 toolchain: a patched clang and an open-source SDK. It needs no Microsoft XDK and runs on Linux, macOS and Windows. GitHub Actions builds every push and pull request with it (see [Versions](#versions)).

> [!WARNING]
> The Xenon Forge build is experimental. It compiles and links, but it has not been tested on a console yet. Use the XDK build for releases until it has.

Requirements:

- Linux: `git`, `curl`, `tar`, `xz`, `python3` (3.11 or later) and a host C++ compiler (`c++`).
- Windows: see the [Xenon Forge README](https://github.com/landaire/xenon-forge#non-nix) (Visual Studio Build Tools, long paths enabled).

Buck2 and the toolchain download on the first build:

```sh
bin/buck2 build -m release -m ppc64-ilp32 //Sunrise2:Sunrise3 --out out/Sunrise3.xex
```

On Windows, run `bin\buck2.cmd` in place of `bin/buck2`.

`-m ppc64-ilp32` is required. Game and system code call the plugin's hooks, so the hooks must use the console's calling convention. The default 32-bit PowerPC code generation does not preserve the full 64-bit registers that console code expects.

How the build is put together:

- [`Sunrise2/BUCK`](Sunrise2/BUCK) is the build target and [`Sunrise2/xex.toml`](Sunrise2/xex.toml) the XEX manifest. (`xex.xml` belongs to the XDK build.)
- [`Sunrise2/xf/`](Sunrise2/xf) lets the XDK sources compile against the Xenon Forge SDK. The sources select it with `#ifdef XENON_FORGE`:
  - `xdk_compat.h` maps the XDK and xkelib names onto the SDK.
  - `xdk_compat.cpp` holds the parts of xapilib and the C runtime the plugin uses. That includes a small `vsnprintf`, file and event wrappers over the kernel's `Nt*` calls, `XapiThreadStartup`, and the module entry that runs C++ static constructors.
  - `imports.S` declares, by ordinal, the kernel and XAM imports the SDK does not have yet. The ordinals come from xkelib's `.def` files.
  - `ini.cpp` reads and writes `Sunrise3.ini` without SimpleIni, which needs the C++ standard library. Saving rewrites the whole file from the default template, so comments and unknown keys a user added are not kept.
- The Xenon Forge revision is pinned in [`.buckconfig`](.buckconfig).

### XDK

Open `Sunrise3.sln` in Visual Studio 2010 with the Xbox 360 XDK installed, and build the `Release_LTCG` configuration.

### Versions

Builds are named with a Bungie-style build string, `{seq}.{yy}.{mm}.{dd}.{hhmm}.{branch}`, for example `00042.26.12.17.0534.main`. `seq` is the GitHub Actions run number and the time is UTC.

- Every push to a branch runs [`build.yml`](.github/workflows/build.yml). It computes the build string with [`scripts/compute-build-string.sh`](scripts/compute-build-string.sh), builds `Sunrise3.xex`, uploads it as the artifact `Sunrise3-<build string>`, and tags the commit with the build string.
- The build string is compiled into the plugin, which prints it to the debug output when it loads. The XEX version is `0.0.{seq}.0`.
- Pull requests run [`build_pr.yml`](.github/workflows/build_pr.yml) and build as `untracked version`, with no tag. Local builds and XDK builds are untracked too.
- When a release is published on a build tag, [`release-assets.yml`](.github/workflows/release-assets.yml) attaches that build's `Sunrise3.xex` to it.

To ship an update, push to the `release` branch and publish a GitHub release on the build tag that run created (`{seq}.….release`). Consoles running an older `release` build install it at their next boot. Builds of the `release` branch compile in the updater ([`Sunrise2/update/`](Sunrise2/update)) with `-c sunrise.auto_update=true`, plus the build's seq and time.

Updater notes for maintainers:

- [`tests/update/run.sh`](tests/update/run.sh) tests the updater's TLS, HTTP and release parsing on Linux against the real GitHub, natively and as big-endian PowerPC under `qemu-ppc`. `build_pr.yml` runs it on every pull request.
- The trusted roots are in [`Sunrise2/update/trust_anchors.h`](Sunrise2/update/trust_anchors.h), generated by [`scripts/gen-trust-anchors.sh`](scripts/gen-trust-anchors.sh). If GitHub ever moves to a certificate authority outside them, add its roots and publish a release while the old chain still works. A build can only update through the roots it carries.
- BearSSL 0.6 is vendored, unchanged, in [`third_party/bearssl/`](third_party/bearssl).

## Credits

- [craftycodie](https://github.com/craftycodie): the original Sunrise plugin, Halo hooks and addresses
- Byrom: Sunrise 3
- [landaire](https://github.com/landaire): the [Xenon Forge](https://github.com/landaire/xenon-forge) toolchain and SDK, used for the XDK-free build
- FreestyleDash team: xkelib
- iMoD1998: `Detour.h`
- lehvak: the Halo 3 custom map patch
- Brodie Thiesfield: [SimpleIni](https://github.com/brofield/simpleini), used by the XDK build
- Thomas Pornin: [BearSSL](https://bearssl.org/), the TLS client of the automatic updater (MIT licence)
