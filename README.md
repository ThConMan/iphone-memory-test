# iPhone memory test

A small app that checks whether an iPhone lets an app use memory at fixed addresses, and see the same memory at several addresses at once. Some game ports depend on this.

It only touches its own memory and sends nothing anywhere. It contains no game code or game files.

Results show on screen. **Copy** puts them on the clipboard, and they are also saved as `results.txt` in the Files app.

GitHub Actions builds an unsigned `.ipa`, which you sign and install with a sideloading tool. To build it yourself on a Mac, run `./build.sh`.
