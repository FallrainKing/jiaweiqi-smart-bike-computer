# LCDWiki ES3C28P 2.8-inch ESP32-S3

LCDWiki/Surenoo [ES3C28P](https://www.lcdwiki.com/res/ES3C28P/) 2.8-inch ESP32-S3 display module.

## Hardware

- ESP32-S3R8 (8MB Octal PSRAM), 16MB Flash
- 2.8" IPS 320x240 (ILI9341, SPI)
- FT6336G capacitive touch (I2C 0x38, shared with codec)
- ES8311 audio codec + SC8002B amplifier + onboard microphone
- TP4054 Li-ion charging, battery ADC on GPIO9 (200K/200K divider)
- WS2812 RGB LED on GPIO42
- MicroSD slot (SDMMC 4-bit)

The board shares its hardware design with the Freenove ESP32-S3-DISPLAY-2.8-LCD.
Pin assignments were taken from the vendor schematic and IO allocation table.

## Build

```sh
python3 scripts/build.py lcdwiki-es3c28p
```

Flash over the native USB port (enumerates as /dev/ttyACM0):

```sh
idf.py -p /dev/ttyACM0 flash monitor
```
