# Driving Drivers Source Code

This is the source code of the Dreamcast homebrew indie game "Driving Strikers".

This code is released under the GPL-3 license.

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
