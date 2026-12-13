
# FlashBIOS 3.5

FlashBIOS is a small Cromwell-based Xbox BIOS that does one job: it boots the console and lets you reflash the modchip (or lock/unlock the HDD). You can flash over the network, from the HDD or from a disc. It can run from flash, or as `flashBIOS.xbe` from a dashboard.

3.5 builds on Kekule-OXC/Flashbios (3.0.3, commit `a5cf26b`). That in turn descends from the 2004 Team Xecuter / psyko_chewbacca release, with later work by cromwelldev and Ryzee119.

I wanted to add the ability to flash PrometheOS from Flashbios, and added some extra tweaks where I saw fit. 

> **Danger:** flashing can brick your console. Keep a known-good bank, a recovery chip or an external programmer within reach.

## Files

| File | Use |
|---|---|
| `flashbios-256k.bin` | For a 256K bank or a 256K chip |
| `flashbios-1mb.bin` | The 256K image repeated 4 times, for a 1MB bank |
| `flashBIOS.xbe` | Run it from a dashboard without flashing it |

For a 512K bank or the whole 2MB X3 chip, repeat the 256K image to fill it (see "Image size and banks" below).

Build: 2026-12-09, GCC 9.5.

## Tested on hardware 
Tested on a real Xecuter 3 (stock CPLD) and on an R3DUX/Xecuter 3.1 clone with R3DUX CPLD 1.5, flashing from the recovery chip:
- **Banks of 1MB or smaller:** a 256K image into a 256K bank, a 512K image into a 512K bank and a 1MB image into a 1MB bank, then booting it from the switches. Every bank works, including those in the upper MB (bank 56, bank 5678).
- **2MB:** a 2MB image (PrometheOS) flashes across the whole chip and boots, on both.
- **Builds:** the images in this folder were built with GCC 9. A GCC 13 build broke D-pad navigation in the menu (see Building).

## Compatibility
- **Xecuter 3 (Purple, Red / White):** needs no CPLD changes, and its CPLD is not modified by this project. FlashBIOS can flash from the XBE or from the recovery chip (Power+Eject).

- **R3DUX / Xecuter 3.1 (X3 clone):** CPLD 1.5 mentioned in this README are for the R3DUX only. To boot any BIOS other than the R3DUX-branded FlashBIOS from the recovery chip, the CPLD needs the 1.5 update, same applies to flash a bank of 1MB or smaller from the recovery chip. A CPLD update needs a CPLD programmer, think Lattice JTAG or Flashcat.
- **Without a CPLD update,** you can still flash from the XBE, but banking may not work as intended - flashing a 2MB PrometheOS image will work.

## What's new in 3.5

### Flashing
- **Full 2MB flashing on the Xecuter 3.** When FlashBIOS finds an X3 (`0xF500 == 0xE1`) and the image is 2MB, it saves `0xF502` and selects the whole 2MB through the software bank (`0x8E`). After flashing it restores the saved value. Before this, a 2MB image (for example PrometheOS) stalled halfway, because the second MB aliased onto the first through the 1MB bank set by the switches. Images of 1MB or smaller are not affected: they go to the bank the switches select, as before.
- **The console powers off after flashing** instead of resetting, so the new BIOS first runs from a cold boot.
- **Flash vs file compare** before the HDD flash confirm dialog. It shows how many bytes differ, the first difference, and a map of which 64K blocks differ (`X` = differs, `.` = same, grouped per 256K). This is only set for flashing from HDD, not for flashing from the web page. 
- **Safer programming loop.** The toggle-bit poll now also checks DQ5 (chip timeout). If the chip times out, it is reset to read mode and the retry logic reports the failing address. Before, the loop could spin forever.

### Network flashing
- 2MB uploads are now accepted. Accepted sizes: 256KB, 512KB, 1MB and 2MB.
- Uploads over `0x280000` bytes are refused, and a failed allocation no longer carries on with a NULL buffer.
- `start`/`end` in `handle_post()` are now initialised.
- The web pages have been updated: "FlashBIOS 3.5" title, shorter text, updated help links. The X logo has been removed to save ROM space, so `/1` now returns a 404.


### Boot screen
- The system info (Xbox version, flash chip, X3 status) now stays on screen. Menu actions clear only the area below it.
- The flash line now shows the raw IDs, e.g. `Flash: XECUTER3 (2048K) (01 ad)`.
- New **X3 status line** with the raw `F501`/`F502` values and the active bank (soft bank or switches; 256K / 512K / 1MB / 2MB).

### HDTV / video
- **Conexant (1.0–1.3) and Focus (1.4) now use YUV in HDTV mode**, as edlf/XBlast do. This fixes blue showing up as green on component and HDMI adapters.
  - Conexant: `IN_MODE` (`0xC6`) changed from `0x98` to `0x9C`.
  - Focus: YUV matrix bypass enabled (`0x92 |= 0x04`).
  - GPU: the YUV PRAMDAC setup now also applies to these encoders in HDTV mode.
- **New: 480p on 1.6 (Xcalibur).** It uses the full 0x90-register table from XBlast OS and XBlast's GPU totals (779×524), with 60×40 margins for HDMI overscan.

### Other
- The help text now points to xbox-scene.info and the xbox-scene Discord server instead of www.xbox-scene.com.
- The HTTP server header is now `FlashBIOS/3.5`.

## Menu

Use the D-pad to move and A to select. In confirm dialogs, Black confirms and White cancels.

| Option | What it does |
|---|---|
| Enable Network Flashing | Starts DHCP, falling back to `192.168.0.99/24` after about 60 s. Open `http://<ip>/` and upload a 256K, 512K, 1M or 2M image. It flashes straight away. `curl -F bios=@bios.bin http://<ip>/0` also works. |
| Load BIOS from HDD | Lists `C:\bios`, compares the chosen file against the flash, asks for confirmation, then flashes |
| Load BIOS from Disc | Looks for `BIOS.BIN`, `LINUXBIO.BIN`, `XECUTER.BIN`, `LINUX.BIN`, `CROMWELL.BIN` or `BIOSUPD1.BIN` and flashes it **without asking** |
| Unlock HDD / Lock HDD | Uses the HDD key from the EEPROM |

**Xecuter 3 bank switches:** the switches select a 256K bank (1–8), a 512K bank (12, 34, 56, 78) or a 1MB bank (1234, 5678). For example, 1MB bank 1234 = on on off off and 1MB bank 5678 = off on off off. With the switch disconnected the X3 defaults to bank 1234. See the next section for how to flash a specific bank.

## Flashing a specific bank

> **Note:** FlashBIOS is not a bank manager. It flashes the bank the modchip has selected. That said, we've tried hard to accommodate every combination of bank and image size.

To flash a specific bank, boot FlashBIOS with the **hardware DIP switches**, then change the switches to the bank you want **while FlashBIOS is running**:

```
 1. DIP switches -> a bank that holds FlashBIOS
    (or boot the recovery chip: Power+Eject)
          |
          v
 2. Power on. FlashBIOS starts and runs from RAM,
    so it doesn't need its own bank any more.
          |
          v
 3. In the FlashBIOS menu, set the DIP switches
    to the bank you want to flash:
      256K : 1 2 3 4 5 6 7 8
      512K : 12  34  56  78
      1MB  : 1234  5678
          |
          v
 4. Flash an image the same size as that bank.
    (A 2MB image always goes to the whole chip,
     whatever the switches say.)
          |
          v
 5. The console powers off. Power on again:
    it boots the bank the switches select,
    which is the bank you just flashed.
```

Tips:
- **The X3 line on the boot screen is read once, at boot.** It still shows the old bank after you move the switches.
- **Flash from the HDD to check the target.** Its compare reads the bank the switches now select before you confirm. Network and disc flashing have no compare.
- **Don't move the switches during a flash.** Set them first, then flash.

**Booted from PrometheOS? It doesn't work the same.** PrometheOS selects banks in software, through the software bank register (`F502`). When FlashBIOS is started from PrometheOS (from a PrometheOS slot, or as the XBE), that software bank is usually still active. The DIP switches are then ignored, and an image of 1MB or smaller goes to the software bank instead. You can see this on the boot screen's X3 line: `soft bank` means software selection, `switches` means the DIP switches are in charge. To flash a specific bank, boot FlashBIOS from the DIP switches or the recovery chip, as shown above. 2MB images are not affected: they always go to the whole chip.

## Building

Build on Linux or WSL (tested with Ubuntu 24.04 and GCC 9.5) with `build.sh` in the source folder:

```bash
sudo apt install build-essential gcc-9 gcc-9-multilib perl python3   # once
bash build.sh
```

`build.sh` copies the source to `~/fbbuild35` (the source folder is not changed) and converts the line endings. It fixes the `xbe.S` typo, builds with `gcc-9 -fcommon` and checks that the image fits. Then it writes `flashbios-256k.bin`, `flashbios-1mb.bin` and `flashBIOS.xbe` into this folder (or into the folder given as its argument). Two builds of the same source differ in 38 bytes: the gzip timestamp and the hashes stored in the image.

**Use GCC 9.** A build with Ubuntu 24.04's default GCC 13 compiles and boots, but on hardware the D-pad no longer moves up and down in the menu. `build.sh` uses `gcc-9` and warns if `CC_BIN` names another compiler.


**Check that it fits:** the compressed image must end before `0x3FE00`, because the top-of-ROM boot code starts there. `imagebld` does not check this, so `build.sh` does, and stops if the image is too big.

A 2MB image on an Xecuter 3 fills the whole chip, so it is always correct.

## Known issues
- Disc flashing has no confirmation and no image-size check, and the compare runs only for HDD flashing.
- Disc flashing reads at most 1MB, so a 2MB image on a disc is cut in half and the first half is flashed. Use the network or the HDD for 2MB images.
- In `lwip/webserver.c`, `lineBufpos` is a `char` and wraps after 127 characters. Long browser request headers can overflow it. Use `curl` if browser uploads misbehave.
- Unlock HDD shows "Confirm Lock HDD?", and cancelling still resets the console.
- Most errors hang the console (`while(1)`).
- The `xbe.S` typo and the `-fcommon` requirement are not fixed in the source yet. `build.sh` works around both.
- Only GCC 9 builds are known to work. GCC 13 builds lose D-pad menu navigation; the cause hasn't been found.

## Credits
Team Xecuter (original Xecuter FlashBIOS, 2004), the Xbox Linux / Cromwell team, cromwelldev, Ryzee119, Kekule, psyko_chewbacca, edlf, Team Resurgent. Apologies if i missed anyone. 

Licensed under the GPL; see `COPYING`.
