# Motivation ScreenSaver

**A little inspiration, right when you need it.**

A minimal screen saver for **macOS (Apple Silicon)** and **Windows 10 / 11 (64-bit)** that brings uplifting quotes to your screen while you take a break. Choose any system font (or auto-rotate fonts per quote), set how often quotes change, toggle movie and anime attributions, add your own custom quotes, and watch subtle line sketches draw beside the words.

## Features

- **2,420 built-in quotes** across original motivation, movie, and anime collections, plus your own custom quotes
- **Progressive line sketches** across 7 themes (*discipline, ambition, loneliness, success, confidence, philosophy, resilience*) matched to each quote
- **Customizable typography & layout** — Minimal, Serif, and Monospaced styles, system font picker, auto-change font per quote, Left/Center/Right alignment, and text scale
- **3 dark backgrounds** — Black, Charcoal, and Midnight blue
- **Smart rotation** — configurable interval, smooth fade transitions, shuffle, and recent-repeat avoidance

## Install

[Download the latest version](https://github.com/ankjha149-alt/MotivationScreenSaver/releases/latest) for your platform:

### macOS (Apple Silicon, macOS 11+)

1. Unzip `MotivationScreenSaver-2.5-AppleSilicon.zip`.
2. Move `MotivationScreenSaver.saver` into `~/Library/Screen Savers` (create the folder if needed).
3. Open **System Settings > Screen Saver**, choose **Motivation ScreenSaver**, and click **Options** to customize.

### Windows (Windows 10 / 11, 64-bit)

1. Unzip `MotivationScreenSaver-2.5-Windows-x64.zip`.
2. Right-click `MotivationScreenSaver.scr` and choose **Install**.
3. Windows opens **Screen Saver Settings** with Motivation ScreenSaver selected—click **Settings...** to customize (or double-click `.scr` to preview fullscreen).

## Building the Windows Version from Source

Requires MinGW-w64 (`brew install mingw-w64` on macOS, or MSYS2/MinGW-w64 on Windows):

```bash
cd windows
make zip
```

This produces a standalone `MotivationScreenSaver.scr` (with all 2,420 quotes embedded and no external DLL dependencies) and packages `MotivationScreenSaver-2.5-Windows-x64.zip`.

## License

MIT — see [LICENSE](LICENSE).
