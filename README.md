# Project ITERUM: N-Gage Once More

Low-level Nokia N-Gage emulator for Windows, Linux and Android. In development since October 2026.

Developed by RazvanG · [github.com/razvang-dev](https://github.com/razvang-dev)

**[Download for Windows and Linux](https://github.com/razvang-dev/project-iterum/releases/latest)** · Nokia firmware is required and not included

## About

Project ITERUM is a low-level emulation system for the Nokia N-Gage, developed with one goal: proper, accurate emulation of the original games through faithful reproduction of the original hardware.

Rather than simulating the phone's software, ITERUM models the hardware beneath it and boots Nokia's genuine, unmodified firmware from reset. Both the N-Gage (Starship) and the N-Gage QD (Aquarius) are supported, each with its own memory layout, peripherals and behavior.

### The hardware

CPU and memory timing are based on genuine hardware measurements. The system also emulates the display, flash storage, memory cards, audio DSP, SIM, and a virtual cellular network.

### Game Mode

Game Mode starts your games directly on the N-Gage QD, without the phone's start-up, home screen or menus. It is powered by FastBoot™, developed specifically for Project ITERUM: instead of booting the phone, it restores the saved state of one that is already running. The same low-level emulation runs underneath. If the saved state cannot be reused, ITERUM boots the phone again.

### Memory cards and ECP

Retail games use the original firmware's MMC and filesystem stack. ITERUM gives every virtual card an identity before it is inserted, as a real card has one. For games with Enhanced Copy Protection (ECP) it is worked out from the game's own data; the game itself is not changed.

Read-only (R/O) cards behave like retail game cards and refuse to be written. Writable (R/W) cards behave like ordinary ones.

## Firmware required

> **ITERUM does not work without Nokia firmware, and the firmware is not distributed with this emulator.**
> You have to add your own firmware files. Please do not ask for them or post them in issues or pull requests.

- **Windows and Linux:** choose your MCU and PPM firmware files under **Phone** in the launcher.
- **Android:** no APK is provided. Bundle your own firmware files and compile the app yourself, see [BUILDING.md](BUILDING.md).
  Your APK then contains the firmware, so keep it to yourself.

Games are not included either.

## Screenshots

### Desktop

| Main window | Running a game |
| --- | --- |
| ![Main window of the desktop launcher](docs/screenshots/desktop-main.png) | ![Desktop launcher with a game running](docs/screenshots/desktop-game.png) |

### Android

| Mission select | In a game | A game's debug overlay | Linux on the N-Gage |
| --- | --- | --- | --- |
| ![Mission select screen of a game](docs/screenshots/android-mission-select.jpg) | ![Dialogue scene in a game](docs/screenshots/android-game.jpg) | ![Debug and cheat overlay in a game](docs/screenshots/android-debug-overlay.jpg) | ![System information in Linux](docs/screenshots/android-linux.jpg) |

| N-Gage (NEM-4) | N-Gage QD (RH-29) |
| --- | --- |
| ![Home screen of the N-Gage](docs/screenshots/android-ngage-home.jpg) | ![Home screen of the N-Gage QD](docs/screenshots/android-ngage-qd-home.jpg) |

Some screenshots are from earlier builds.

## Contents

| Folder | Contents |
| --- | --- |
| [core/](core/) | Emulator core, Windows and Linux launcher, tools, tests and hardware notes |
| [android/](android/) | Android app and its build scripts |
| [docs/](docs/) | Validation reports |
| [BUILDING.md](BUILDING.md) | How to build for each platform |

Features and usage: [desktop](core/README.md) and [Android](android/README.md).

## Licence

Copyright 2026 RazvanG. ITERUM is released under the [PolyForm Noncommercial License 1.0.0](LICENSE).
You may use, change and share it for noncommercial purposes. Commercial use is not allowed.
Third-party parts keep their own licences, see [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).

<details>
<summary>Full licence text</summary>

#### Acceptance

In order to get any license under these terms, you must agree to them as both strict obligations and conditions to all your licenses.

#### Copyright License

The licensor grants you a copyright license for the software to do everything you might do with the software that would otherwise infringe the licensor's copyright in it for any permitted purpose.  However, you may only distribute the software according to Distribution License and make changes or new works based on the software according to Changes and New Works License.

#### Distribution License

The licensor grants you an additional copyright license to distribute copies of the software.  Your license to distribute covers distributing the software with changes and new works permitted by Changes and New Works License.

#### Notices

You must ensure that anyone who gets a copy of any part of the software from you also gets a copy of these terms or the URL for them above, as well as copies of any plain-text lines beginning with `Required Notice:` that the licensor provided with the software.  For example:

> Required Notice: Copyright Yoyodyne, Inc. (http://example.com)

#### Changes and New Works License

The licensor grants you an additional copyright license to make changes and new works based on the software for any permitted purpose.

#### Patent License

The licensor grants you a patent license for the software that covers patent claims the licensor can license, or becomes able to license, that you would infringe by using the software.

#### Noncommercial Purposes

Any noncommercial purpose is a permitted purpose.

#### Personal Uses

Personal use for research, experiment, and testing for the benefit of public knowledge, personal study, private entertainment, hobby projects, amateur pursuits, or religious observance, without any anticipated commercial application, is use for a permitted purpose.

#### Noncommercial Organizations

Use by any charitable organization, educational institution, public research organization, public safety or health organization, environmental protection organization, or government institution is use for a permitted purpose regardless of the source of funding or obligations resulting from the funding.

#### Fair Use

You may have "fair use" rights for the software under the law. These terms do not limit them.

#### No Other Rights

These terms do not allow you to sublicense or transfer any of your licenses to anyone else, or prevent the licensor from granting licenses to anyone else.  These terms do not imply any other licenses.

#### Patent Defense

If you make any written claim that the software infringes or contributes to infringement of any patent, your patent license for the software granted under these terms ends immediately. If your company makes such a claim, your patent license ends immediately for work on behalf of your company.

#### Violations

The first time you are notified in writing that you have violated any of these terms, or done anything with the software not covered by your licenses, your licenses can nonetheless continue if you come into full compliance with these terms, and take practical steps to correct past violations, within 32 days of receiving notice.  Otherwise, all your licenses end immediately.

#### No Liability

***As far as the law allows, the software comes as is, without any warranty or condition, and the licensor will not be liable to you for any damages arising out of these terms or the use or nature of the software, under any kind of legal claim.***

#### Definitions

The **licensor** is the individual or entity offering these terms, and the **software** is the software the licensor makes available under these terms.

**You** refers to the individual or entity agreeing to these terms.

**Your company** is any legal entity, sole proprietorship, or other kind of organization that you work for, plus all organizations that have control over, are under the control of, or are under common control with that organization.  **Control** means ownership of substantially all the assets of an entity, or the power to direct its management and policies by vote, contract, or otherwise.  Control can be direct or indirect.

**Your licenses** are all the licenses granted to you for the software under these terms.

**Use** means anything you do with the software requiring one of your licenses.

</details>

This project is not affiliated with or endorsed by Nokia. Nokia and N-Gage are trademarks of their owner.

## Special thanks

Thank you to Michael Fitzmayer for his NEM-4 research and DSP firmware, used under the [MIT licence](THIRD-PARTY-NOTICES.md).
