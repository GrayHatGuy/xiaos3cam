# xiaos3cam

Wi-Fi camera firmware for the Seeed XIAO ESP32S3 Sense. It supplies pictures to
[BambuHelper_tdongleS3](https://github.com/GrayHatGuy/BambuHelper_tdongleS3) and to any
browser or device on the LAN. Based on Espressif's CameraWebServer example (Apache-2.0).

**Firmware:** [releases](https://github.com/GrayHatGuy/xiaos3cam/releases) · **Release notes:** [v0.01](RELEASE_NOTES_v0.01.md)

## First setup

1. Flash the `-Full.bin` from the latest release at address `0x0`, for example with
   [ESP Web Flasher](https://espressif.github.io/esptool-js/) (hold **BOOT** while plugging the board
   in), or build and upload with `pio run -t upload`. Then open the USB terminal (`pio device monitor`).
2. Join the Wi-Fi network `xiaos3cam-XXXX`. The terminal prints its password every 10 s.
3. Open `http://192.168.4.1/config` if it doesn't appear by itself. Choose your 2.4 GHz network,
   enter its password, set a fixed IP address, and save.
4. The camera restarts and prints its address over USB. Enter that address (numbers only) in the
   **Print camera** box on the BambuHelper settings page (v0.05 or later), or on its Wi-Fi setup page.

The setup network comes back after 30 s without Wi-Fi at boot, or 5 minutes after losing it.
Once connected, the same settings page is at `http://<ip>/config`.

## Addresses

| URL | Returns |
|---|---|
| `http://<ip>/` | Live view and status page |
| `http://<ip>/capture` | One baseline JPEG with Content-Length. BambuHelper uses this by default |
| `http://<ip>/stream` and `http://<ip>:81/stream` | MJPEG video, up to 3 viewers in total |
| `http://<ip>/status` | Status as JSON |
| `http://<ip>/config` | Settings |

`http://xiaos3cam.local/` also works in browsers, but not on the dongle. If you use more than one
camera, change `DEVICE_NAME` in `include/config.h` for each.

There is no login: anyone on the LAN can view the camera and change its settings. Don't forward
its ports to the internet.

## Defaults

320x240 JPEG, quality 12, one frame buffer, 10 fps limit, no flip, 160 MHz. Flash keeps any
changes made on the settings page. BambuHelper refuses pictures over 40 KB; the status report
warns when one is.

## Power

- The camera turns off after 30 s without a request. The first picture after that is slower.
- Wi-Fi sleeps between beacons when idle.
- Battery saver mode: 80 MHz when not streaming, lower transmit power, 5 fps limit, and sensor
  standby when the camera is off.

Battery measurement is optional: BAT+ to D0 through 200k, D0 to GND through 200k, with 100 nF from
D0 to GND. Then turn on "Measure battery on D0". Below 3.3 V for about a minute the board goes into
deep sleep, checks every 15 minutes, and restarts above 3.5 V.

## Other camera boards

`pio run -e esp32cam` builds for the AI Thinker ESP32-CAM. For another board, copy that environment
in `platformio.ini` and use its `CAMERA_MODEL_...` name from `include/camera_pins.h`.

## License

[Apache-2.0](LICENSE). Derived from the CameraWebServer example in
[arduino-esp32](https://github.com/espressif/arduino-esp32), Copyright Espressif Systems (Shanghai)
PTE LTD, in Seeed Studio's XIAO ESP32S3 variant. The camera, network, web and power code was rewritten.
