# LCDWiki ES3C28P 引脚映射（2.8寸 ESP32-S3 显示模块）

来源：官方原理图 `2.8inch_ESP32-S3_Display_Schematic.pdf` + `ESP32-S3芯片IO资源分配表.xlsx`
（原始文件在 `/tmp/es3c28p/`，资料页：https://www.lcdwiki.com/res/ES3C28P/）

## 主控
- ESP32-S3R8（8MB Octal PSRAM，GPIO26–37 为 PSRAM 专用不可用）
- 16MB Flash (QSPI 25VQ128)
- 原生 USB（GPIO19=D-，GPIO20=D+）→ 系统枚举为 /dev/ttyACM0，免 BOOT 进下载模式
- TP4054 锂电充电，ME6217 3.3V LDO（音频独立供电）

## 显示屏 ILI9341（2.8" IPS 240×320，SPI，面板型号 QD2833）
| 信号 | GPIO |
|------|------|
| CS   | GPIO10 |
| MOSI (SDA) | GPIO11 |
| SCK  | GPIO12 |
| MISO | GPIO13 |
| DC/RS | GPIO46（高=数据，低=命令；注意是 strapping 脚） |
| RST  | 与 ESP32 复位共用（EN），无独立 GPIO |
| 背光 | GPIO45（高电平点亮；strapping 脚） |

### 方向标定（实测 2026-10-18）
- 竖屏 240×320，`DISPLAY_SWAP_XY=false`
- 最终方向：**`DISPLAY_MIRROR_X=true, DISPLAY_MIRROR_Y=false`**（内容相对面板原生旋转 180°，整机 USB 口朝下安装时文字正向）
- 触摸同步：`swap_xy=0, mirror_x=1, mirror_y=0`
- 镜像组合排查记录：无镜像=文字倒；MX+MY=水平镜像字；仅 MY=仍镜像；**仅 MX=正确**

## 电容触摸 FT6336G（I2C 地址 0x38，与 ES8311 共总线）
| 信号 | GPIO |
|------|------|
| SCL | GPIO15 |
| SDA | GPIO16 |
| RST | GPIO18（低复位） |
| INT | GPIO17（触摸时低电平） |

## 音频 ES8311（I2C 地址 0x18）
| 信号 | GPIO |
|------|------|
| I2S MCLK | GPIO4 |
| I2S BCLK | GPIO5 |
| I2S DOUT | GPIO6 |
| I2S LRCK/WS | GPIO7 |
| I2S DIN | GPIO8 |
| 功放使能 | GPIO1（**低电平使能**，SC8002B 功放） |
- 板载麦克风接 ES8311 MIC1P/N → 支持语音唤醒/对话

## 电源检测
- 电池 ADC = GPIO9（200K/200K 分压 → 读数为实际电压一半）

## SD 卡（SDMMC 4线）
| 信号 | GPIO |
|------|------|
| CLK | GPIO38 |
| CMD | GPIO40 |
| D0  | GPIO39 |
| D1  | GPIO41 |
| D2  | GPIO48 |
| D3  | GPIO47 |

## 其他
- WS2812 RGB 灯 = GPIO42（单线）
- BOOT 按键 = GPIO0
- 空闲可用 GPIO：GPIO2、GPIO3、GPIO14（码表速度传感器可接这里）
- 串口0：TXD=GPIO43 / RXD=GPIO44
