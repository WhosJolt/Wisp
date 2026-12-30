# Wisp

A very small music player for Windows with lyrics that stay on top of the screen.
It is one program, `wisp.exe`. Nothing to install.

## Start

1. Unzip the folder somewhere it can stay, like `C:\Wisp`. Keep it out of Program Files, because Wisp saves its settings in a `data` folder next to itself.
2. Open `wisp.exe`. Windows may say "Windows protected your PC", because the program isn't signed. Choose **More info**, then **Run anyway**.
3. For your own songs, press **Choose music folder**.
4. For free Spotify, a browser or another player, turn on **Follow other apps** at the bottom left, then play something there.

The words show in the box you drew at the top of the screen. To move it, hold **Ctrl** and drag the words. To resize it, press **Ctrl+Alt+M**, pull an edge, then press Enter.

Closing the window keeps the music and lyrics going. Right-click the flame next to the clock to quit.

## Keys

| Anywhere, also in a game | |
|---|---|
| Ctrl+Alt+L | lyrics on or off |
| Ctrl+drag the words | move the lyrics |
| Ctrl+Alt+M | move or resize the lyrics |
| Ctrl+Alt+. and Ctrl+Alt+, | words earlier or later, remembered for that song |
| media keys | play, next, previous (while Wisp plays) |

In the window: Space plays or pauses, Ctrl+Left and Ctrl+Right change the song, Ctrl+F searches, right-click a song for more.

## Where the words come from

Wisp looks in this order:

1. Word timing you tapped in yourself.
2. A `.lrc` file with the same name next to the song. Word stamps like `<00:12.30>` work.
3. Lyrics saved inside the song file.
4. LRCLIB (lrclib.net), a free community database. It needs no account and has no request limit. Wisp sends the title, artist, album and length, once per song, and keeps the answer in `data\lyrics`. You can turn this off in Settings.

LRCLIB does store word by word timing, but its own documentation calls those songs the exception. Most have timing per line. For those Wisp estimates when each word starts, from the number of syllables, and the panel says "words estimated". You can turn the estimate off.

LRCLIB doesn't state a license for the lyrics people upload, so treat them as something to read along with, not to republish.

**Exact words for a song you love:** play it, press the small circle above the lyrics, and tap Space as each word starts. Enter saves. This works for your own files, in any language.

**Words late on every song?** That's usually Bluetooth headphones. Use *Shift every song's words* in Settings.

## Over Roblox and other games

The lyrics are a normal window of Wisp's own, set to stay on top and let clicks through. Wisp never opens, reads, changes or hooks a game.

- **Windowed and borderless:** shows on top.
- **Roblox F11:** Roblox developers describe it as borderless, so it should show on top. This hasn't been tried with the real game yet.
- **"Fullscreen" in most newer games:** Windows usually runs it as borderless behind the scenes, so it should show.
- **True exclusive fullscreen (some older games):** the game owns the whole screen and the lyrics won't show. Pick borderless in that game.

While something sits on top of a game, Windows has to combine the two pictures, which can cost a tiny bit of delay. Ctrl+Alt+L hides the lyrics when you don't want that.

## Check the memory yourself

Settings, at the bottom, shows the live number. It counts the memory only Wisp uses, which is what Task Manager's Processes tab shows. To compare from outside, paste this in PowerShell while a song plays:

```powershell
(Get-Counter '\Process(wisp)\Working Set - Private').CounterSamples.CookedValue / 1MB
```

Why it stays small: no hidden browser, about half a second of sound in memory at a time, the window is painted in thin strips so no full picture of it is kept, and everything heavy (reading tags, shrinking covers, downloading lyrics, the folder window) runs in a helper that closes after a moment. You may see a second `wisp.exe` for a second when that happens.

These make it bigger: m4a, aac and wma files (Windows' own decoder gets loaded), and Follow other apps.

## Files it plays

mp3, flac, ogg, wav and aiff with its own decoders. m4a, aac and wma through Windows. Opus only if Windows can play it.

## Where to get music files

- **Bandcamp:** pays artists directly, downloads as MP3, FLAC and more. Many albums let you name your price, and some are free.
- **iTunes Store, Qobuz, 7digital, Amazon Music:** buy single songs or albums as files. This is separate from their streaming plans, whose downloads only work in their own apps.
- **Free Music Archive:** free and legal, mostly independent artists. Each song says what you may do with it.
- **CDs you own:** Windows' older Windows Media Player can copy them to MP3 or FLAC.

Songs ripped from YouTube or Spotify break those services' rules, so Wisp has nothing for that.

## Build it from the source

Everything is in `source`. With the mingw-w64 compiler (on Windows: w64devkit), run `sh build.sh`. The result is `source/build/wisp.exe`.

To remove Wisp, quit it and delete its folder.
