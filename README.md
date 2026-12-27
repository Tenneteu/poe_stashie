# Stashie 0.1.0

A POEFixer plugin for Path of Exile 2 that sorts your bag into stash tabs by your own rules. For example, all jewels go to the tab "S3" and all essences to "Essence", with one click on **Transfer**.

> **Account risk.** This plugin moves items with automated mouse and keyboard input. The game's [terms of use](https://www.pathofexile.com/legal/terms-of-use-and-privacy-policy) forbid automation, and accounts can be closed for it. Use it at your own risk.

## Install

In POEFixer choose **Add from GitHub** and enter `https://github.com/Tenneteu/poe_stashie`. Needs a POEFixer version that can list stash tabs (365 or later).

## Set up

1. Open your stash once, so the plugin learns the names of your tabs.
2. In the plugin's settings, open **Rules** and choose a tab under **Goes to** for each kind of item you want sorted. Rules that are "Not set" are skipped.
3. Open your stash and inventory and point at the **Transfer** button above the bag. Each item that will move shows its target tab. The number on the button is the number of items.
4. Click **Transfer**.

At first nothing moves until you choose a tab. Items without a rule stay in the bag, and so do items in the left column (see **Bag**).

## Rules

The first rule from the top that fits an item decides.

- **Conditions**: item group, name, class, modifier, rarity, item level, waystone tier, stack size, identified, corrupted. All of them must fit. In text fields, `a | b` means either.
- **Goes to**: a stash tab, **Keep in bag**, or **Game affinity**, which leaves the choice to the affinities you set in the game.
- **When the tab is full, use**: an optional second tab.

Tabs are remembered by name. If a tab is renamed or missing, its items stay in the bag and the rule shows "not found". If several tabs share a name, the position tells them apart.

A specific rule belongs above a general one: put "unique jewels" above "Jewels". **Add rule at the top** does that.

## Stopping a run

Right-click, press the stop key (End) or the Transfer key. A run also stops when the game loses focus, the inventory or stash closes, you change area, the POEFixer menu opens, an item is on the cursor, or POEFixer itself uses the mouse. If POEFixer cannot tell which tab is open, nothing is clicked.

**Preview only** under **Running** shows the targets and sends no input.

Do not use it together with POEFixer's own auto-stash. Close the chat before a run. The guild stash is not supported.

## Dump files

After each run, and with **Write a dump file now**, the plugin writes a file to `dumps` in its own folder: bag items, tab names, your rules and the steps of the run. The newest 40 are kept. Nothing is sent anywhere, the plugin has no network code.

## Not verified in game yet

The tests use a simulated stash. These points need the real game:

- whether all tabs are listed, also in folders and out of view, and whether the open tab is reported
- switching by a click on the tab and by the arrow keys
- Ctrl+Shift+click to ignore affinities
- groups of items that are newer than the item table, and catalysts, which are found by their English name

## Build

Run `build.ps1` on Windows with MSVC x64 and the Windows SDK. It downloads the pinned POEFixer SDK, checks its hash, runs the tests and creates `poe_stashie.zip`. Use `-Sdk <path>` for a local SDK copy. A version tag starts the release workflow.

## Credits and licence

GPL-3.0, see [LICENSE](LICENSE). The button, the paced clicks, the input code and the item class table come from or follow [Quick Stash](https://github.com/POEFixer/QuickStash) by Omer Faruk ARPA and POEFixer contributors (GPL-3.0). JSON for Modern C++ by Niels Lohmann (MIT). The idea of sorting by rules comes from the Stashie plugin for ExileCore; none of its code is used.
