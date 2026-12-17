# VBoyColorQOL changelog

## devbuild13 (development branch)

- Keep the menu open without a game and document Start + Select under Hotkeys.
- Clear individual bindings with Esc during capture or the Unmap shortcut before capture. Preserve cleared slots across restarts.

## devbuild12 (development branch)

- Let GLFW gamepad input take over from idle XInput in Automatic mode. Add distinct Controls icons and a troubleshooting tip on the Input source page.

## devbuild11 (development branch)

- Show mapped gameplay and menu actions in the input tester. Label both binding columns and draw a device symbol on assigned inputs.
- Support keyboard and additional controller shortcuts for X, Y and Edit, including preset transfers.

## devbuild10 (development branch)

- Select one gamepad input source with a timed preview. Show the active source in the input tester. Settings v37 preserves existing mappings.

## devbuild9 (development branch)

- Add a live gamepad tester below Controller presets, stick clicks and configurable Edit. Preserve Edit in settings and custom presets.
- Improve binding capture, raw axis handling and support optional local GLFW mappings.

## devbuild8 (development branch)

- Export all custom desktop and VR presets together. Pick a .txt file in Controller Presets with a controller or pointer. Import adds new names in one save and reports the result in a popup.
- Retain single-preset transfers, settings v35 and the existing app version.

## devbuild7 (development branch, not a published release)

- Shared controller preset collection and import/export in roms/Controller Presets, with legacy migration and compatible cross-app mapping application.
- Move VB first-use warning into Controller presets; remove duplicate Settings toggle. Successful apply status uses amber.
- Restore header focus after search; Down returns to the grid instead of B. Editable scrolling UTF-8 text caret with controller and pointer support.
- Dev ZIP suffix devbuild7; in-app version and settings format unchanged.

## devbuild6 (development branch, not a published release)

- VB text-entry L/R shortcuts and labels; mode-based button labels and reset defaults independent of adapter connection.
- Global standard gamepad X/Y menu mapping, separate from VB gameplay and per-game mappings (settings v35).
- Protected Standard/VB profiles plus named custom standard-controller snapshots with local validated import/export, rename, update and delete.
- Compact selection edge glow. Dev ZIP suffix devbuild6; in-app version unchanged.

## devbuild5 (development branch, not a published release)

- US/JP and category choices filter to matching games, combining with search and color packs; display visible/total counts, preserve Recents.
- Controller Up from the first row reaches header chips, Left/Right selects, A activates, Down/B returns. Search and Clear search removed from picker; clear active search with R/Y while focused on Search or submit blank.
- Single normal Card selection frame with a restrained edge halo; Compact and List selection retained.
- Dev ZIP suffix devbuild5; in-app version and settings/metadata formats unchanged.

## devbuild4 (development branch, not a published release)

- Name the 24-game layout Compact view; pixel-align its header grid icon and use a rounded rectangular toggle.
- Center the metadata group and title independently in Card and Compact views, caching fitted title positions with labels.
- Inset the Compact selection frame and retain the normal Card selection frame. List selection uses a subtle amber tint and slim left indicator.
- Dev ZIP suffix devbuild4; in-app version and settings format unchanged.

## devbuild3 (development branch, not a published release)

- Optional Homebrew-last priority in Settings > Library; applies before all Library sort priorities except Homebrew, never changes Recents. Settings v34 migrates v33.
- Six-column, four-row overview toggle next to Search and accessible via L/X picker. Restores normal view on exit; compact metadata and native-size captions.
- Native-scale normal Card titles to address irregular repeated thin letters; tighter amber frame around selected tiles replaces broad glow.
- Dev ZIP suffix devbuild3; in-app version unchanged.

## devbuild2 (development branch, not a published release)

- Editable display names in Game details, with blank to reset and B to cancel.
- Custom titles persist by ROM identity, appear in Library/Recents and affect alphabetical ordering and search without renaming files.
- Optional name metadata comments preserve legacy category/score/favorite rows. Dev ZIP suffix devbuild2; in-app version unchanged.

## devbuild1 (development branch, not a published release)

- Manual US/JP region tags in Game details, independent of category, score and favorites.
- Split US/JP sorting row below A–Z; selected region first, favorites within it, remaining games alphabetical.
- Region badges in Card/List/Recents; older metadata rows default to None. Region extension records preserve the original four-field format; old builds may drop the region comments if they rewrite metadata.
- Dev ZIP suffix devbuild1; in-app version stays v1.0.0-beta.12.5.

## v1.0.0-beta.12.5 — Initial public beta

Quality-of-life changes to VBoy Color for Windows desktop and PC VR. The existing Beetle VB core and upstream visual/color features are retained.

- GPA raw joystick support, controller profiles, recovery, VR pointer behavior and menu opening chord.
- Removed upstream updater and About; revised sidebar, Support, clock and button hints.
- Bundled Virtual Color Breakout (18 color packs total), base-game pack filenames, preserved CRC/size aliases and normalized title matching shared by Library and gameplay.
- Square four-column library, List/Card toggle, scores, categories, favorites, independent Recents (10), direct sorting and search, manual cover priority, compact badges and aligned color-pack dots.
- ROM-content metadata, default Saves subfolder and non-overwriting legacy SRAM migration on Windows.
- Reusable artwork/icon textures, visible-row rendering, cached measurements, improved folder reload and stale-result handling.
- First-use GPA warning, navigation/input isolation, safer individual file replacement, SRAM retry and failure handling, folder-copy protection.
- Updated README and bundled instructions.
- Compact menu-only successful save-state confirmation, smooth search icon, release-based Select/Edit chord handling, and independently saved controller-mode mappings/hotkeys (settings v32).
- Successful state loading resumes silently, including via desktop hotkeys; failures remain visible.
- Stable Library startup position during background metadata sorting; configurable 12/24-hour clock with Small (upstream), Medium and Large sizes, defaulting to Small and 24-hour (settings format 33).
- Compact six-row List view with square artwork and separate title, region and metadata lanes; catalogue-based remote cover matching across common ROM filename suffixes.
- Automatic categories for recognized original releases, canceled games and known homebrew; explicit categories (including Unassigned) override defaults. Scores and favorites are never inferred. Guard invalid binding indices, avoid repeat blocked thumbnail-queue scans and unchanged subtitle glyph work.
