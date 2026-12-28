# WTF Guardian

A tiny, standalone guardian for World of Warcraft's `WTF/` folder: the place WoW keeps your settings, keybinds, macros, Edit Mode layouts, and every addon's SavedVariables.

**Zero dependencies. Zero AI. Nothing installed inside the game.** One executable for Linux, one `.exe` for Windows. It only reads and copies files that WoW itself writes. It never touches the game process, memory, or input, and it works with Retail, WoW: Forever, and every Classic flavor.

## Why

Two things quietly eat `WTF/`:

1. **Addon bloat.** A few addons write huge SavedVariables files (quest databases, auction scans, debug traces). Oversized files slow logins and logouts and make corruption more likely.
2. **Random wipes.** Patch 12.1.7 brought reports of UI layouts, keybinds, macros, and addon profiles vanishing on a random relog or disconnect ([Wowhead report](https://www.wowhead.com/news/playing-talebound-can-delete-your-ui-keybinds-and-macros-in-patch-12-1-7-save-a-384049)). A single backup is not enough if the backup itself gets overwritten by the wiped state. WTF Guardian keeps rolling snapshots and **refuses to rotate healthy backups when `WTF/` suddenly shrinks or loses core files**.

## Quickstart

```sh
wtf-guardian                 # audit every detected flavor (read-only)
wtf-guardian --check         # same, explicitly
wtf-guardian --backup        # snapshot WTF/ for every detected flavor
wtf-guardian --list-backups  # show stored snapshots
wtf-guardian --restore latest --flavor _retail_
wtf-guardian --weekly        # check + back up if 7 days have passed
```

Useful options:

| Option | Meaning |
| --- | --- |
| `--wow-root <path>` | WoW install folder, a flavor folder such as `_retail_`, or a Wine/Proton prefix. `WOW_ROOT` works too. |
| `--flavor <name|all>` | Limit to one flavor: `_retail_`, `_forever_`, `_classic_`, `_classic_era_`, `_anniversary_`, `_ptr_`, ... (default: all detected) |
| `--backup-dir <path>` | Where snapshots are stored |
| `--keep <N>` | Healthy snapshots kept per flavor (default 5) |
| `--warn-file-mb <MB>` / `--warn-total-mb <MB>` | Bloat thresholds (defaults 10 MB per file, 50 MB total) |
| `--interval-days <N>` | `--weekly` interval (default 7) |
| `--force` | Back up even when the wipe guard objects, or restore while the game is running |

### Finding the game

On Linux, WoW usually runs through Steam Proton (often to reach the Battle.net launcher) or Wine. WTF Guardian scans Proton prefixes under native and Flatpak Steam, `~/.wine`, Lutris (`~/Games`), and Bottles. On Windows it checks the usual `Program Files` and drive-root locations. Every folder named like `_something_` that contains a `WTF/` counts as a flavor.

### Where backups live

Always **outside** `WTF/`, so a game bug that wipes `WTF/` cannot touch them:

- Linux: `$XDG_DATA_HOME/wtf-guardian/backups` or `~/.local/share/wtf-guardian/backups`
- Windows: `%LOCALAPPDATA%\WTF-Guardian\backups`

Each snapshot is `<backup-dir>/<flavor>/WTF-YYYYMMDD-HHMMSS/` (UTC) with a copy of `WTF/` and a small `manifest.ini`.

## The wipe / shrink guard

Before an automatic backup, WTF Guardian compares the current `WTF/` with the newest healthy snapshot for that flavor. It refuses to back up, and leaves every existing backup alone, when:

- `WTF/` is empty,
- total size **or** file count dropped by more than 40%, or
- a core settings file that had content is now missing or 0 bytes (`bindings-cache.wtf`, `macros-cache.txt`, `config-cache.wtf`, `layout-local.txt`, `AddOns.txt`, `Config.wtf`, Edit Mode caches).

It then exits with status 2 and tells you to run `--restore latest`. If you shrank `WTF/` on purpose (for example by deleting addons), re-run with `--force`. A forced backup of damaged data is kept but marked unhealthy, so it never becomes the baseline and `--restore latest` skips it.

An empty `macros-cache.txt` is normal if you have never saved a macro, so `--check` reports it only as a note. It counts as a wipe only when an earlier healthy backup had macros in it.

## Restoring

`--restore latest` (or `--restore WTF-YYYYMMDD-HHMMSS`) first copies the current `WTF/` to `<backup-dir>/<flavor>/pre-restore-YYYYMMDD-HHMMSS/`, then puts the snapshot back. Even a restore can be undone. Close the game first; the restore refuses while a WoW client is running unless you pass `--force`. If more than one flavor is installed, add `--flavor`.

## Weekly schedule

**Linux (systemd user timer):**

```sh
mkdir -p ~/.config/systemd/user
printf '[Unit]\nDescription=WTF Guardian weekly check and backup\n[Service]\nType=oneshot\nExecStart=%h/.local/bin/wtf-guardian --weekly\n' > ~/.config/systemd/user/wtf-guardian.service
printf '[Unit]\nDescription=Run WTF Guardian weekly\n[Timer]\nOnCalendar=weekly\nPersistent=true\n[Install]\nWantedBy=timers.target\n' > ~/.config/systemd/user/wtf-guardian.timer
systemctl --user enable --now wtf-guardian.timer
```

**Linux (cron):** `0 12 * * 1 $HOME/.local/bin/wtf-guardian --weekly`

**Windows (Task Scheduler):**

```bat
schtasks /Create /SC WEEKLY /D SUN /TN "WTF Guardian" /TR "\"C:\Tools\wtf-guardian.exe\" --weekly" /ST 12:00
```

`--weekly` records its last run in `<backup-dir>/state.ini`, so running it daily is harmless: it only checks and backs up once the interval has passed. If the wipe guard trips, the run is not marked done, so the warning comes back next time.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/wtf-guardian --self-test
```

Windows (MSVC): `cmake -S . -B build -A x64 && cmake --build build --config Release`. The Windows build links the static runtime, so the `.exe` needs no extra DLLs.

## Design

C++20 standard library only: `<filesystem>`, `<chrono>`, `<fstream>`. No third-party libraries, no network, no background service. Directory scans never follow symlinks. GitHub Actions builds and self-tests Linux and Windows on every push.

## License

MIT
