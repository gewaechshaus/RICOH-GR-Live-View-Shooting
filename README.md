# RICOH GR Live View for M5Stack StickS3

Use the StickS3 as a small wireless viewfinder and remote shutter for your Ricoh GR. This fork has been tested with a **RICOH GR IV Monochrome on firmware 1.11** and an **M5Stack StickS3**.

[Firmware branch](https://github.com/gewaechshaus/RICOH-GR-Live-View-Shooting/tree/codex/sticks3-firmware) · [Print the hot-shoe adapter](cad/README.md) · [Detailed guide in English](README_EN.md) · [简体中文](README_ZH.md)

## What the fork adds

- **Fixed landscape display.** The status icons, text, menus, and live view stay horizontal. Use Button B to switch between live view and the remote shutter.
- **Two-axis level.** The line tilts with camera roll and moves up or down with pitch. It is calibrated for the tested hot-shoe mounting. A different mounting angle requires recalibration.
- **Three brightness levels.** Dark, Normal, and Bright are selected from the StickS3. The last choice, image mirroring, and level visibility are saved across restarts.
- **Faster live-view resume on the GR IV.** Pausing stops the image stream and keeps camera Wi-Fi ready for up to 30 seconds. Resume during that window to reuse the connection. When camera Wi-Fi starts again, the StickS3 can use the first beacon and cached channel, with a fallback if the channel has changed.

## Install on the StickS3

Use PlatformIO Core and a USB-C data cable. These commands build and upload this fork to the StickS3. The TinkerZhang listing in M5Burner is the upstream distribution.

```sh
git clone --branch codex/sticks3-firmware https://github.com/gewaechshaus/RICOH-GR-Live-View-Shooting.git
cd RICOH-GR-Live-View-Shooting
pio run -e m5stack-sticks3 -t upload
```

If PlatformIO cannot find the StickS3, add `--upload-port <port>`. On macOS, the port usually appears as `/dev/cu.usbmodem…`. To inspect serial logs, run `pio device monitor -b 115200`.

## Pair a GR IV Monochrome

1. Turn on the camera. Enable wireless communication and open its Bluetooth pairing screen.
2. In the StickS3 model guide, press **B** until **GR IV** is selected, then confirm with the **blue button (A)**.
3. Confirm the pairing request on the camera. If it asks for the GR IV passkey, use `123456`.
4. Wait for live view. Pairing and camera Wi-Fi settings are saved for the next start.

For other camera models and their support status, see the [detailed setup guide](README_EN.md#first-time-connection).

## Controls

| Input | Action |
| --- | --- |
| **Blue button (A)** | Take a photo. When the firmware reports the camera is asleep, press once to request a reconnect. |
| **B × 1** | Toggle live view. When paused, A remains the remote shutter. |
| **B × 2** | Mirror the live-view image. |
| **B × 3** | Cycle **Dark → Normal → Bright**. The initial setting is Normal. |
| **B × 4** | Show or hide the two-axis level. |
| **Hold B for 3 seconds** | Clear the camera pairing and return to the model guide. |
| **Hold power for about 1.2 seconds** | Turn off the StickS3. |

## Focus in LiveView

On the GR IV Monochrome, select **Select AF** or **Pinpoint AF** and set the AF point to the center of the Ricoh's screen. The translucent yellow corners on the StickS3 mark the center of the preview.

- Half-press the Ricoh's shutter to focus. The corners briefly turn green when the camera confirms focus. Keep the shutter half-pressed to reframe, then press it fully to take the photo.
- Press the blue button on the StickS3 to autofocus and take a photo immediately. Both shutter buttons work from the same LiveView screen.

The corners stay centered if you move the AF point on the camera. The GR supplies the focus confirmation over Wi-Fi, while the guide uses a fixed position.

## Hot-shoe mount

The printable adapter uses the two M2 mounting holes on the back of the StickS3. The CAD guide covers the flat and upright variants, the two M2×4 flat-head screws, and recommended print settings. [STL, STEP, and mounting instructions](cad/README.md)

## Build and test

```sh
pio run -e m5stack-sticks3
pio test -e native
```

PlatformIO produces `.pio/build/m5stack-sticks3/firmware.bin` as an application image. For initial setup, use the upload command above so PlatformIO writes the bootloader, partition table, and application at their respective offsets.

## Credits and licenses

Firmware licensed under [GPL-3.0](LICENSE). [Upstream project by sky18Dragon](https://github.com/sky18Dragon/RICOH-GR-Live-View-Shooting)

Status icons are from Lucide. [Lucide](https://lucide.dev/) · [License notice](LICENSE-Lucide)
