# The app

Shows the generations of a badge, and resets it. One code for Mac and iPhone.

- **Mac:** plug the badge in with a USB cable that carries data. It shows up by
  itself, two badges as well. Bluetooth works, too.
- **iPhone:** Bluetooth only, as iPhones do not let apps talk to USB devices.
  Press KEY1 until the badge shows its stats (GEN and MET), then tap its name.

The badge needs the firmware from the same build.

## Install

**Mac**, macOS 13 or newer: `BadgePets-mac.zip` from the release. The app is not
signed by a registered developer, so macOS stops it the first time. Open it
once, then allow it in System Settings, Privacy & Security, "Open Anyway".

**iPhone**, iOS 16 or newer, needs a Mac with Xcode 16: open
`BadgePets.xcodeproj`, choose your team under Signing & Capabilities, change
the bundle identifier if Xcode says it is taken, choose your phone and press Run.
With a free Apple ID the app runs for 7 days, then it has to be installed again.

## Development

`test/badge_host.c` is a badge on a computer that runs the real console. After a
debug build, `app/trial.sh mac path/to/BadgePets.app some/dir` tries the app against
it. GitHub does that on every push, for the iPhone in the simulator. Bluetooth
and USB themselves are not covered by that.
