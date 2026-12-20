# Installing CYD-DDS

Wire the two boards first: [hardware.md](hardware.md). Then two one-time jobs: the CYD's first firmware, over USB, and the ATmega16's firmware plus its bootloader, with a
USBasp. After that, both are updated from the touchscreen or the web page ([user-guide.md](user-guide.md#updates)).

## The CYD

From a release, with esptool (`pip install esptool`):

```sh
esptool.py --chip esp32 --port /dev/cu.usbserial-XXXX write_flash 0x0 cyd-full.bin
```

From the source: `cd cyd-firmware && pio run -e cyd -t upload`.

At the first start, touch calibration runs (tap the crosses), then the setup hotspot opens (user guide, Wi-Fi
setup). To calibrate again at any time, hold a finger on the screen while the CYD starts.

## The ATmega16: application and bootloader

This is the one visit with the USBasp. It writes the application and the bootloader, and changes one fuse, so
that later AVR updates come from the CYD over the link.

| | Before | After |
|---|---|---|
| Flash 0x0000–0x37FF | application | application, with a trailer (length and CRC) at 0x37FC |
| Flash 0x3800–0x3FFF | empty | the bootloader (2 KB) |
| hfuse | 0xC9 | 0xC8: BOOTRST on, so every reset starts at the bootloader |
| lfuse | 0x3F | unchanged |

What the bootloader does at each reset: it starts the application straight away if the application's CRC is
good, unless the application asked it to wait for an update (the link's ENTER_BOOT command) or the link's SCK
line is held high for 50 ms. Otherwise it waits for the CYD. The DAC sits at mid-scale meanwhile.

### Steps

1. Power the DDS board from its own supply. Unplug the CYD's link cable from the ISP header, and plug in the
   USBasp.
2. Check the chip answers: `make -C avr-firmware readfuses`. Expect lfuse 0x3F, hfuse 0xC9.
3. Build and write (one chip erase, then application and bootloader as one verified 16 KB image, then hfuse):

   ```sh
   make -C avr-firmware all image boot boot-size
   make -C avr-firmware boot-flash CONFIRM=install-bootloader
   ```

   To install a particular release, check out its tag first. The written image is `build/full.hex`: the
   application with its trailer, and the bootloader at 0x3800.
4. `make -C avr-firmware readfuses` again: expect hfuse 0xC8.
5. Unplug the USBasp, plug the CYD's link cable back in, and power-cycle the DDS board. The LCD shows
   `CYD-DDS v0.2`, and the CYD's Settings → VERSIONS shows AVR 0.2.

### If something goes wrong

- **The CYD shows AVR 0.0:** the bootloader is waiting because the application isn't
  valid. Run **Install AVR** on the CYD, or over USB: `SYST:UPD:LOC:BEG <size>,"<sha256>",AVR`, the blocks, then
  `SYST:UPD:LOC:END` (developer guide).
- **Nothing answers at all:** go back to the USBasp and repeat step 3. The chip can always be rewritten this way;
  the bootloader can't lock you out.
- **To go back to no bootloader:** `make -C avr-firmware flash fuses CONFIRM=erase-stock` writes the plain
  application and hfuse 0xC9.
