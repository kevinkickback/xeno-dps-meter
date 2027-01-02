![Xeno Combat Tools: Quick Arts diamond palette, party damage meter and companion Art cooldowns](images/header.png)

## ✨ Features

- **DPS Meter:** Compare party DPS, critical-hit rate, biggest hits and total damage.
- **Quick Arts:** Execute Arts directly instead of scrolling through the hotbar/palette.
- **Combo Arts Cooldowns:** See when companions have Break, Topple and Daze Arts ready.

## 🚀 Getting Started

Supports **Monado Next 0.1.7** and **XC1DE NS2 Recomp 0.0.4** on Windows x64, with a completed **Nintendo Switch 2 Edition 2.0.0** setup.

1. Close the game and extract `Xeno-Combat-Tools-*.zip`. [Published downloads](https://github.com/kevinkickback/xeno-dps-meter/releases/latest)
2. Run **Install Xeno Combat Tools.cmd**, choose the target recomp, and select the game binary (**`xcde.exe`** or **`xc1de_boot.exe`**).
3. Start through your usual launcher.

The ZIP contains prebuilt DLLs for both targets. Keep `installer/` with the CMD files. First installation still builds the game-side loader; compatible updates replace only the DLL.

## 🎮 Controls

| Action | Keyboard | Controller |
|---|---|---|
| Toggle Quick Arts | **F2** | Hold **Select / View / −**, then click **R3** |
| Show or hide meter | **Shift + F2** | Tap **L3 + R3** while locked |
| Unlock and move meter | **Ctrl + F2**, then arrow keys | Hold **L3 + R3**, then D-pad |
| Resize unlocked meter | **+ / −** | **L / R** shoulders |
| Lock and keep position | **Ctrl + F2** | **B / Cancel** |

The meter scales with the game viewport and remembers its proportional position and size. Use the controls above while unlocked; mouse input always passes through to the game. It hides in menus and detected cutscenes, and keeps tracking when temporarily hidden.

### Quick Arts

Hold both triggers—**LT + RT** (Xbox), **ZL + ZR** (Switch), or **L2 + R2** (PlayStation)—to access Talent Arts, Monado Arts and other center actions. While holding them, use **Up/Down** to select and **Confirm** to activate. Release both triggers to resume Quick Arts.

### Feature settings

**Monado Next:** Use **F1 → Cheats → Xeno Combat Tools** to enable or disable each feature.

**Recomp:** There is no in-game cheats menu. Edit **`xeno.ini`** beside `xc1de_boot.exe`; use `1` to enable a feature or `0` to disable it:

```ini
[Overlay]
DpsMeter=1
ComboArtsCooldowns=1

[Controls]
QuickArts=1
```

## 🛠️ Help and development

- [Installation and settings](installation.md): both launchers, feature toggles, INI preferences, updates, removal and troubleshooting.
- [DLL development](dll-mod.md): current architecture, compatibility checks, build/update commands and validation.
- Each published release includes a SHA-256 checksum and GitHub build provenance. Verify with `gh attestation verify <downloaded-zip> --repo kevinkickback/xeno-dps-meter`.

Local prompt textures are decoded with [bcdec](https://github.com/iOrange/bcdec) by Sergii Kudlai, under the MIT license included with the source and release notices.

## 📄 License

Xeno Combat Tools is an independent add-on. [GPL-3.0-or-later](../LICENSE) · [Monado Next](https://github.com/danekon1/monado-next) · [XC1DE NS2 Recomp](https://github.com/MorpheusCode117/xc1de-ns2-recomp)

The release ZIP contains compiled mod DLLs and minimal installer support. The matching **Source code** download on each GitHub release provides the corresponding source.
