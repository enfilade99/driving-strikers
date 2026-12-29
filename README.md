# Driving Strikers DC99

An unofficial update for **Driving Strikers** on the Sega Dreamcast, by [DC99.net](https://dc99.net). It runs at
60fps and plays online on its own DC99 server, built to cut the lag, for the Broadband Adapter and the modem.

### [Download the patcher (Windows)](https://github.com/enfilade99/driving-strikers/releases/latest/download/Driving-Strikers-DC99-Patcher.exe)

You need your own copy of the game: the digital CDI from [Itch.io](https://reality-jump.itch.io/driving-strikers).
The patcher contains no artwork, music or other files from the original game.

## How to play

1. Unpack the game you bought (it comes as a .7z file), open the patcher and pick your Driving Strikers CDI. It makes a new disc, **Driving Strikers DC99.cdi**, next to it.
   Your original is not changed. Windows may warn about an unknown program: choose **More info**, then **Run anyway**.
2. Copy the new CDI to your GDEMU SD card, or burn it to a CD-R.
3. In the game choose **ONLINE** and enter a name. Press **Y** to host a game, or pick one from the list and press **A**.

This is a separate server from the original game's, so you only meet people who have this patch. There is no account to make. Everyone needs the current patch to play together; the game tells you if yours is too old.
The server runs up to 4 games at once, with up to 4 players in each. Player names, scores and the time of each match are
shown publicly in the game and on the server's page.

## What's new

- Online play on a DC99 server, with rankings
- Less waiting between your controller and your car online, and smoother cars over the modem
- A much higher frame rate
- A choice of steering: point where you want to go, or drive it like an RC car
- Buttons you can change
- A second jump in the air, and a boost meter
- More camera distances and faster menus
- Fixes for crashes, floating cars and the freeze after a goal

## Something went wrong?

If the game crashes it shows a blue text screen. Take a photo of it and [open an issue](https://github.com/enfilade99/driving-strikers/issues):
the numbers on it show where it happened.

## Credits

- **Driving Strikers** was made by **Reality Jump and LD2K**: Luke Benstead (main programmer) and David Reichelt
  (art director). They released its source code under the GPL-3. DC99 is not connected with Reality Jump; please don't send them
  questions about this version.
- **Cypress** ([cypressru](https://github.com/cypressru)): the Dreamcast network fixes from
  [POPSurf](https://github.com/cypressru/POPSurf), used with permission (`tools/kos`).
- **DC99.net** (enfilade): this version and its server. Much of the code was written with Claude, an AI made by Anthropic.

## Building

GitHub builds everything on each change: see `.github/workflows`. `dreamcast.yml` makes the Dreamcast program and the
Windows patcher, and `server.yml` the match server. The lobby and installer are in `tools/server`. Working notes are in `NOTES.md`.

This code is released under the GPL-3 license, like the original.

---

# From the original README, by Reality Jump

## Purchasing the Game

 * You can find the digital Dreamcast release of Driving Strikers on [Itch.io](https://reality-jump.itch.io/driving-strikers)
 * The physical Dreamcast release is still currently available from [Wave Game Studios](https://www.wavegamestudios.com/platform/dreamcast/driving)
 * The Android release of the game is available (free to play!) on the [Google Play Store](https://play.google.com/store/apps/details?id=uk.co.realityjump.strikers&hl=en-US)
 * The PC + Linux version of the game is available from [Steam](https://store.steampowered.com/app/2384430/Driving_Strikers/)

## Donations and Support

If you find this source code release useful, please consider supporting our lead developer with caffiene or donations via Patreon.

 - Ko-Fi: https://ko-fi.com/kazade
 - Patreon: https://www.patreon.com/kazade

Patrons get to advance access to technical posts and future source code releases.

## History

Driving Strikers was developed using the Simulant game engine over a period of 2 years. It is
the first indie game to implement extensive online gameplay.

This version of the source code has been updated since the original release; a number of bugs have
been fixed but there may be some regressions.

I'm releasing the source code to give an example of using Simulant, and also for those interested in
reading through the networking code.

Simulant has changed a lot since Driving Strikers was released (changes currently in the "next" branch). Strikers
uses the soon-to-be legacy "main" branch of Simulant.

## Building

 - Install the "simulant-tools" package
 - Run `simulant update -b main` to download the Simulant libraries and tools
 - Run `simulant build dreamcast`

If you have purchased the game you can add the "assets" folder to the tree and run `simulant package dreamcast`.

Note there are some liberally licensed third party libraries in here too:

 - [bearssl](https://www.bearssl.org/), used for HTTPS (MIT)
 - [netcode.io](https://github.com/netcode-io/), used for game networking (BSD 3-Clause)
 - [monocypher](https://monocypher.org/), crypto library (CC0 / BSD 2-Clause)
 - [qrcodegen](https://www.nayuki.io/page/qr-code-generator-library), QR code generator (MIT)

## Special Thanks

Special thanks goes to David Reichelt who contributed to the codebase (as well as being the lead artist for the game!)

## Contributions

Contributions are welcome! Please open an issue or pull request. Perhaps in future an updated and improved official release will happen!

One large (but future-proofing) change that would be appreciated is switching the codebase to use the "next" branch of Simulant which includes lots of enhancements (but is a complete change in API!)
