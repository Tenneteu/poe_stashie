# Stashie 0.4.1

A POEFixer plugin for Path of Exile 2 that sorts your bag into stash tabs by your own rules. For example, all jewels go to the tab "S3" and all essences to "Essence", with one click on **Transfer**. A second button takes items from the stash into the bag, your own search buttons fill the stash's search box, and **Juice Map** brings a waystone to six modifiers.

![Simulated demo: choose a stash tab for each kind of item, mark bag cells that stay, and one click on Transfer sorts the bag. Then the 6 Mods button finds finished waystones in the Maps tab, Transfer Filtered takes them into the bag, and Juice Map uses orbs on a waystone until it has six modifiers](docs/stashie.gif)

> **Account risk.** This plugin moves items with automated mouse and keyboard input. The game's [terms of use](https://www.pathofexile.com/legal/terms-of-use-and-privacy-policy) forbid automation, and accounts can be closed for it. Use it at your own risk.

## Install

In POEFixer choose **Add from GitHub** and enter `https://github.com/Tenneteu/poe_stashie`. Needs a POEFixer version that can list stash tabs (365 or later).

## Set up

1. Open your stash once, so the plugin learns the names of your tabs.
2. In the plugin's settings, open **Rules** and choose a tab under **Goes to** for each kind of item you want sorted. Rules that are "Not set" are skipped.
3. Open your stash and inventory and point at the **Transfer** button above the bag. Each item that will move shows its target tab. The button shows the number of items and their total value in Chaos, whole stacks included. A "+" means that some of them have no known price; point at the button to see how many.
4. Click **Transfer**. It works through the bag cell by cell, down each column from the left: first the items for the game's affinities, then one stash tab after the other.

At first only waystones move, by the game's affinities. Everything else waits until you choose a tab. Items without a rule stay in the bag, and so do items in the left column (see **Bag**).

The button sits where Quick Stash has its own. If you use both plugins, move one of them (**Running**, "Move left or right").

## Rules

The first rule from the top that fits an item decides.

- **Conditions**: item group, name, class, modifier, rarity, item level, waystone tier, stack size, price, identified, corrupted. All of them must fit. In text fields, `a | b` means either.
- **Goes to**: a stash tab, **Keep in bag**, or **Game affinity**, which leaves the choice to the affinities you set in the game.
- **When the tab is full, use**: an optional second tab.

Three special rules are at the top by default. You can move, change or delete them like any other rule.

- **Unidentified**: unidentified items stay in the bag.
- **Waystones (Mapping)**: waystones go where the game's affinity sends them, except the best one, which stays in the bag. The best one has the most modifiers. If several have the same number, item rarity decides, then monster effectiveness, then tier. The game has no item quantity on waystones.
- **For Sell**: items worth at least the given number of Chaos stay in the bag. A stack counts with its total value, which you can switch off in the rule. Prices come from POEFixer (Settings, Prices). An item without a known price does not fit this rule.

Rules from version 0.1.0 are kept, with these three added above them.

Tabs are remembered by name. If a tab is renamed or missing, its items stay in the bag and the rule shows "not found". If several tabs share a name, the position tells them apart.

A specific rule belongs above a general one: put "unique jewels" above "Jewels". **Add rule at the top** does that.

## Taking items from the stash

A second **Transfer** button sits above the stash's "Highlight Items" search box. It takes what the open tab shows into your bag, column by column, as far as it fits. Items on another page of the tab stay. The number is how many items it will take.

With a search in the box it reads **Transfer Filtered** and takes only the items the game itself highlights. If POEFixer cannot read the highlighting, it shows "?" and takes nothing.

Under **Stash** you choose the tabs and folders that are left alone. There the button does not appear and nothing is taken. The game's special currency tab is left alone from the start. Tabs inside a folder can be chosen after you have opened the folder once.

## Search buttons

Below "Highlight Items" the plugin shows your own search buttons. A click types the text into the search box, a second click empties it. Under **Stash** you set the name, the search text and the tab of each button. The text can use everything the game's search knows, regular expressions included, up to 250 characters.

**6 Mods** is there from the start and shows in the Maps tab. It searches for `"Revives Available: 0"`, which waystones with six or more modifiers have. It needs the game in English.

## Juice Map

While the game's currency tab is open and a waystone in your bag has fewer than six modifiers, a **Juice Map** button shows under the bag, right of your gold. Point at it to see which waystone is next. One click finishes one waystone with orbs from that tab:

- normal: Orb of Transmutation
- magic with one modifier: Orb of Augmentation
- magic with two modifiers: Regal Orb
- rare: Exalted Orb, until it has six

The waystone is read again after every orb, and the next orb depends on what is really on it. With several waystones the one with the most modifiers comes first. Unique, corrupted, mirrored and unidentified waystones are left alone, and Greater and Perfect orbs are never used. If the tab does not hold enough orbs, the button is grey and says what is missing. Waystones in bag cells marked to stay count too.

It stops when an orb changes nothing, and on everything listed below. If it stops with an orb in hand, that orb stays in hand.

Under **Maps** you can hide the button or move it.

## Stopping a run

**Move the mouse or click.** That stops both Transfer buttons and Juice Map at once, and no key stays pressed. A slight touch of up to 15 pixels does not count. The stop key (End) and the Transfer key work too. While a search text is typed, only a click or a key stops it.

Input is only sent while the game is the window in front. After a click on Transfer the plugin brings the game back to the front first. A run also stops when another program stays in front, the inventory or stash closes, you change area, the POEFixer menu opens, an item is on the cursor, or POEFixer itself uses the mouse. If POEFixer cannot tell which tab is open, nothing is clicked. Taking items also stops when you open another tab or page, or change the search.

**Preview only** under **Running** shows the targets and sends no input, also for the buttons at the stash and for Juice Map.

Do not use it together with POEFixer's own auto-stash. Close the chat before a run. The guild stash is not supported.

## Dump files

After each run, and with **Write a dump file now**, the plugin writes a file to `dumps` in its own folder: the items in your bag and in the open stash tab, tab names, the search text, your rules and the steps of the run. The newest 40 are kept. Nothing is sent anywhere, the plugin has no network code; it asks POEFixer for prices.

## Not verified in game yet

Moving items by affinity and into a chosen tab, and going back to the first tab, work in the game. The tests use a simulated stash, and these points are still open:

- Juice Map, from the place of its button to using the orbs
- taking items from the stash's special tabs
- for sorting: tabs in folders and out of view, which are reached with the arrow keys
- Ctrl+Shift+click to ignore affinities
- the item rarity and monster effectiveness of waystones, whose places in the game's data can move with a patch
- groups of items that are newer than the item table, and catalysts, which are found by their English name

## Build

Run `build.ps1` on Windows with MSVC x64 and the Windows SDK. It downloads the pinned POEFixer SDK, checks its hash, runs the tests and creates `poe_stashie.zip`. Use `-Sdk <path>` for a local SDK copy. A version tag starts the release workflow.

## Credits and licence

GPL-3.0, see [LICENSE](LICENSE). The button, the paced clicks, the input code, the reading of the game's highlighting, the choice of the open stash tab and the item class table come from or follow [Quick Stash](https://github.com/POEFixer/QuickStash) by Omer Faruk ARPA and POEFixer contributors (GPL-3.0). JSON for Modern C++ by Niels Lohmann (MIT). The idea of sorting by rules comes from the Stashie plugin for ExileCore; none of its code is used.
