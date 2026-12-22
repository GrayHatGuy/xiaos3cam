# xiaos3cam v0.01

First release. Wi-Fi camera firmware for the **Seeed XIAO ESP32S3 Sense**, made as the print camera for [BambuHelper_tdongleS3](https://github.com/GrayHatGuy/BambuHelper_tdongleS3) and usable from any browser on the LAN.

## Features

- **Pictures:** one JPEG per request at `/capture`, live MJPEG at `/stream` and `:81/stream` for up to 3 viewers.
- **BambuHelper defaults:** 320x240, quality 12, baseline JPEG with a known length. The status report warns when a picture is over the 40 KB that BambuHelper accepts.
- **Setup without a computer:** the board opens its own Wi-Fi network with a settings page: network, fixed IP address, resolution, quality, frame rate, flip and mirror, power mode. The same page stays available on the LAN.
- **Setup password** made at random on first start and printed over USB. No default password.
- **Reconnects by itself** after a Wi-Fi loss, with growing pauses, and reopens the setup network after 5 minutes without Wi-Fi.
- **Low idle power:** the camera turns off after 30 s without a request, and Wi-Fi sleeps between beacons. Battery saver mode and optional battery measurement.
- **Status** as JSON at `/status` and over USB every 10 s.

## Changes from the CameraWebServer example

Rewritten camera, network, web, settings and power code; the example's face detection and register tools are gone. Both `/capture` and `/stream` are on port 80, with the stream on port 81 as well for compatibility. Wi-Fi details are no longer compiled in. The builder's home-folder path is kept out of the firmware.

## Verification

| Check | Result |
|---|---|
| Build for the XIAO ESP32S3 Sense (Arduino core 2.0.17) | Compiles without errors. 861,633 bytes of flash (25 %), 52,924 bytes static RAM |
| Bootloader and partition table | Identical to the PlatformIO build |
| Images | Searched for user names, home folders, Wi-Fi names and local addresses: none except the setup page's own `192.168.4.1` |

**Not verified:** these exact images have not been flashed to a board. The `esp32cam` environment is included in the source but not in this release. Battery measurement and deep sleep have not been tested on hardware.

## Known limits

- **No login.** Anyone on the LAN can view the camera and change its settings. Do not forward its ports to the internet.
- The first picture after an idle period takes longer, because the camera has to start.
- 2.4 GHz networks only.
- No update over Wi-Fi: updates are made over USB.

## Install

- `xiaos3cam-xiao_esp32s3-v0.01-Full.bin`: first flash, at address `0x0`. Erases saved settings.
- `xiaos3cam-xiao_esp32s3-v0.01-app.bin`: update, at address `0x10000`. Keeps saved settings.

Hold **BOOT** while plugging the board into USB, then write the file, for example with [ESP Web Flasher](https://espressif.github.io/esptool-js/). Set up the board as described in the [README](README.md#first-setup).

SHA-256:

```
89a057bcb59cdbc3cdeaef29d0f7e9f2053cbe3767f59461b897eb4aedee3fc9  xiaos3cam-xiao_esp32s3-v0.01-Full.bin
d03c54824afac1df35865cafde99ebe953f44e0a1a79e07dea4e3184fd468188  xiaos3cam-xiao_esp32s3-v0.01-app.bin
```
