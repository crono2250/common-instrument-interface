# Common Instrument Interface for ESP32

ESP32 + KSZ8091 Ethernet PHYを基準に、EthernetとUSBから同じSCPIコマンドで将来の計測器を制御するための標準実装です。LXIで一般的な識別Webページ、mDNSサービス、SCPI raw TCP（5025）、VXI-11 Coreを提供します。

> このリポジトリはLXI互換開発ベースラインであり、LXI Consortiumによる認証済み製品を示すものではありません。HiSLIP、IPv6、LXI Event Messaging、SRQ callback、認証試験は今後の拡張対象です。

## 対応経路

- Ethernet: ESP32内蔵EMAC + KSZ8091、DHCP、SCPI TCP/5025、HTTP/80、mDNS
- VXI-11: ONC RPC Port Mapper TCP/UDP 111、Core TCP/4000、Async TCP/4001
- USB: ESP32 UART0（115200 8N1）を外付けUSB–UARTブリッジへ接続し、CDC/COMポートとして使用
- 共通SCPI実行層: GPIO、`int32_t`、`uint32_t`、アナログ値のサンプル

## ビルド

ESP-IDF 5.5系をセットアップ後に実行します。

```sh
idf.py set-target esp32
idf.py build
idf.py -p COM3 flash monitor
```

ホスト上のパーサ単体テストはESP-IDFなしで実行できます。

```sh
cmake -S tests -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
```

## 接続例

Ethernet:

```sh
printf '*IDN?\n' | nc cii-esp32.local 5025
```

PyVISA + VXI-11:

```python
import pyvisa

rm = pyvisa.ResourceManager()
with rm.open_resource("TCPIP0::cii-esp32.local::inst0::INSTR") as instrument:
    print(instrument.query("*IDN?"))
```

NI-VISAまたはKeysight VISAを使う反復可能な相互運用試験:

```sh
python scripts/visa_smoke.py --resource "TCPIP0::cii-esp32.local::inst0::INSTR"
```

USB CDC/COM（Python + pyserial）:

```python
import serial

with serial.Serial("COM3", 115200, timeout=1) as port:
    port.write(b"GPIO:DIR 0,OUT;GPIO:OUT 0,HIGH\n")
    port.write(b"DATA:UINT32 0,4294967295;DATA:UINT32? 0\n")
    print(port.readline().decode().strip())
```

詳細は[ハードウェア構成](docs/hardware.md)、[SCPIコマンド](docs/scpi-command-reference.md)、[VXI-11](docs/vxi11.md)、[アーキテクチャ](docs/architecture.md)、[LXI 1.6.2適合ギャップ](docs/lxi-compliance-matrix.md)、[検証計画](docs/lxi-verification-plan.md)を参照してください。
