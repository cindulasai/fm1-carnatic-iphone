# FM1 Carnatic for iPhone

The FM-1 Carnatic instrument as an app: 154 ragas, the concert, lessons and phrases, playable by touch.

## Install it (no App Store, no Mac, no account)

1. On an iPhone or iPad, open **[https://cindulasai.github.io/fm1-carnatic-ipad/](https://cindulasai.github.io/fm1-carnatic-ipad/)** in **Safari**.
2. Tap **Share** (the square with an arrow), then **Add to Home Screen**, then **Add**.
3. Open **Carnatic** from the home screen, turn the iPad sideways and tap **Tap to start**.

It looks and plays like the FM-1's front panel, opens full screen, works without internet and never expires. It needs iPadOS 16.4 or later.
It asks for no permissions and has no accounts, ads or tracking; after the first visit it only checks GitHub for a newer version.

## The native app, by cable (needs a Mac with Xcode)

Once:
1. Install **Xcode** from the App Store, open it, and let it add the iOS platform.
2. Xcode, Settings, Accounts: sign in with an Apple ID (a free one is enough).
3. Plug the device in, unlock it, tap *Trust*, and turn on Settings, Privacy & Security, *Developer Mode*.

Then, each time: `./install.sh`

It finds the device and the signing team by itself and says what is missing. With a free Apple ID the app runs for 7 days, then `./install.sh` renews it; with a paid developer account, a year. Settings are kept.

## Which devices

iOS and iPadOS 17 and later. One app for all of them: the arrangement follows the space there is, upright or across, from an iPhone SE to a 13-inch iPad. This repository and **fm1-carnatic-ipad** hold the same app.

## Safe by design

- **It asks for nothing.** No camera, microphone, photos, contacts or location.
- **No network code at all.** No accounts, ads, analytics or trackers.
- **No outside code runs.** The instrument is compiled in; nothing is downloaded or loaded later.
- **Backups are treated as hostile.** `core/test/fuzz_test.c` feeds thousands of damaged and forged ones to the app's own reader under a sanitizer.
- **Nothing personal in this repository.** `tools/check-private.sh` runs before each commit and push and stops anything that looks private.

## Where the instrument comes from

`core/firmware` is a copy of **fm1-carnatic**, the source of truth. Never edit it here. After a change there:

    core/sync.sh            # copy the latest sources (fm1-carnatic must have been built once)
    core/test/run.sh        # about 45 s: ragas, controls, saves, hostile backups

## Check it without Xcode

    tools/typecheck.sh      # compiles the whole app as an iOS app
    tools/preview.sh        # draws every layout into build/preview, with the real instrument behind it

## Licence

GPL-3.0-only (`LICENSE`); the instrument's parts in `core/LICENSING.md`. Not affiliated with M-VAVE.
