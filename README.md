# WTF Guardian

Keeps your World of Warcraft keybindings and macros safe from wipes, and keeps an eye on addon bloat.

**Start here: the in-game addon.** Most players install addons from CurseForge and set them up in the game's AddOns menu, so WTF Guardian is an in-game addon: a minimap button, an options panel, and slash commands. The original command-line tool stays available as an optional companion that backs up the whole `WTF/` folder outside the game.

| | In-game addon | Companion CLI |
| --- | --- | --- |
| Install | Copy `WTFGuardian` into `Interface/AddOns/` | One executable, nothing inside the game |
| Saves | Keybindings (account and character sets) and macros (global and per-character) | Every file in `WTF/`: settings, keybinds, macros, Edit Mode layouts, addon SavedVariables |
| Where snapshots live | Inside `WTF/`, in `WTF/Account/<account>/SavedVariables/WTFGuardian.lua` | Outside `WTF/`, so a `WTF/` wipe cannot touch them |
| Bloat watch | Per-addon Lua memory use | SavedVariables file sizes on disk |
| Platforms | Any WoW client, Windows or Linux (including Proton) | Linux and Windows executables |

## Why

1. **Random wipes.** Patch 12.1.7 brought reports of UI layouts, keybinds, macros, and addon profiles vanishing on a random relog or disconnect ([Wowhead report](https://www.wowhead.com/news/playing-talebound-can-delete-your-ui-keybinds-and-macros-in-patch-12-1-7-save-a-384049)). A single backup is not enough if the backup itself gets overwritten by the wiped state. WTF Guardian keeps rolling snapshots and never lets a wiped state replace a healthy one.
2. **Addon bloat.** A few addons write huge SavedVariables files. Oversized files slow logins and logouts and make corruption more likely.

## In-game addon

### Install

1. Download the addon zip (from Releases or a CurseForge page) or run `sh scripts/package-addon.sh`, which writes `dist-addon/WTFGuardian-<version>.zip`.
2. Extract it so you have `World of Warcraft/_forever_/Interface/AddOns/WTFGuardian/WTFGuardian.toc` (use `_retail_` or another flavor folder for other clients). The `.toc` targets Interface `16001` (WoW: Forever 1.60.1).
3. On the character screen, open **AddOns** and make sure **WTF Guardian** is enabled.

No libraries are bundled. Linux users running WoW through Steam Proton use the same folder inside the Proton prefix.

### Use

- **Minimap button.** Left-click opens the options panel, right-click takes a snapshot now, and dragging moves it around the minimap. The button sits on the outer edge of the minimap ring, like Questie's icon (v0.2.1). Its tooltip lists the clicks, the hotkey, and the slash commands. Hide it from the options panel or with `/wtfg minimap`.
- **Hotkey.** Bind one under **Key Bindings > AddOns > WTF Guardian > Open WTF Guardian panel**. Nothing is bound by default.
- **Options panel.** Game Menu > Options > AddOns > WTF Guardian. Toggles for automatic snapshots, the minimap button, and the weekly reminder, the memory warning threshold, and buttons for snapshot, restore, list, memory, and wipe check.
- **Slash commands:** `/wtfg` or `/wtfguardian`
  - `/wtfg` opens the options panel
  - `/wtfg snapshot` saves keybinds and macros now
  - `/wtfg list` lists saved snapshots
  - `/wtfg restore [N]` restores healthy snapshot N (1 = newest)
  - `/wtfg check` compares the current state with the last healthy snapshot
  - `/wtfg memory` shows addon memory use
  - `/wtfg minimap` shows or hides the minimap button

### Snapshots

The addon records every binding command and its keys for the active binding set, and for the other set (account or character) when the client allows switching sets outside combat. It records every global and character macro with its name, icon, and body. Snapshots are taken automatically on login and on logout (which includes `/reload` and exiting), and on demand. The last 5 are kept, newest first; an unchanged logout refreshes the newest snapshot instead of adding a duplicate.

### Wipe detection and restore

On login the addon compares the current keybinds and macros with the last healthy snapshot for that character. It treats the state as wiped when:

- macros fell to 0 after the snapshot had some, or fell to a quarter or less of 4 or more, or
- at least half of 5 or more previously bound commands lost their keys.

It then prints the reason and shows a prompt with **Restore** and **Not now**. Nothing is restored unless you choose it. While the state looks wiped, automatic and manual snapshots are skipped, so a wiped state never replaces a healthy snapshot.

A restore puts back the saved keys for each saved binding set and recreates or updates the saved macros, respecting the macro slot limits (macros that do not fit are reported). Character macros are restored only on the character they came from. If you are in combat, the restore waits until combat ends, because the game blocks binding changes in combat. If the current state is healthy, it is saved first so a restore done by mistake can be undone. Macros created after the snapshot are left alone.

### Bloat watch

The addon measures each addon's Lua memory use and warns about addons over the threshold (5 MB by default). Once a week it reminds you to review addon memory. The game does not let addons see file sizes on disk; the companion CLI measures SavedVariables file sizes in `WTF/`.

### Limits

- **Snapshots live inside `WTF/` too.** If the whole `WTF/` folder is deleted, the addon's snapshots go with it. The companion CLI below keeps copies outside `WTF/` for that case.
- The addon cannot copy files, so addon settings (SavedVariables), Edit Mode layouts, and `Config.wtf` are covered only by the companion CLI.
- Restoring depends on the client's binding and macro APIs; see the notes in the source for the defensive checks.

### Development

```sh
luac5.1 -p addon/WTFGuardian/*.lua   # syntax check
lua5.1 tests/addon_test.lua          # offline tests with stubbed WoW API
sh scripts/package-addon.sh          # CurseForge-style zip
```

`.pkgmeta` tells the CurseForge packager to ship only `addon/WTFGuardian/`. GitHub Actions runs the Lua tests next to the CLI builds.

## Companion CLI (optional)

A tiny, standalone guardian for World of Warcraft's `WTF/` folder: the place WoW keeps your settings, keybinds, macros, Edit Mode layouts, and every addon's SavedVariables.

**Zero dependencies. Zero AI. Runs outside the game.** One executable for Linux, one `.exe` for Windows. It only reads and copies files that WoW itself writes. It never touches the game process, memory, or input, and it works with Retail, WoW: Forever, and every Classic flavor.

### Quickstart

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

### The wipe / shrink guard

Before an automatic backup, WTF Guardian compares the current `WTF/` with the newest healthy snapshot for that flavor. It refuses to back up, and leaves every existing backup alone, when:

- `WTF/` is empty,
- total size **or** file count dropped by more than 40%, or
- a core settings file that had content is now missing or 0 bytes (`bindings-cache.wtf`, `macros-cache.txt`, `config-cache.wtf`, `layout-local.txt`, `AddOns.txt`, `Config.wtf`, Edit Mode caches).

It then exits with status 2 and tells you to run `--restore latest`. If you shrank `WTF/` on purpose (for example by deleting addons), re-run with `--force`. A forced backup of damaged data is kept but marked unhealthy, so it never becomes the baseline and `--restore latest` skips it.

An empty `macros-cache.txt` is normal if you have never saved a macro, so `--check` reports it only as a note. It counts as a wipe only when an earlier healthy backup had macros in it.

### Restoring

`--restore latest` (or `--restore WTF-YYYYMMDD-HHMMSS`) first copies the current `WTF/` to `<backup-dir>/<flavor>/pre-restore-YYYYMMDD-HHMMSS/`, then puts the snapshot back. Even a restore can be undone. Close the game first; the restore refuses while a WoW client is running unless you pass `--force`. If more than one flavor is installed, add `--flavor`.

### Weekly schedule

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

### Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/wtf-guardian --self-test
```

Windows (MSVC): `cmake -S . -B build -A x64 && cmake --build build --config Release`. The Windows build links the static runtime, so the `.exe` needs no extra DLLs.

### Design

C++20 standard library only: `<filesystem>`, `<chrono>`, `<fstream>`. No third-party libraries, no network, no background service. Directory scans never follow symlinks. GitHub Actions builds and self-tests Linux and Windows on every push.

### License

MIT
