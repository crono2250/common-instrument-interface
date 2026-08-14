# ESP32 + KSZ8091 標準ハードウェア構成

## Ethernet/RMII

| 信号 | ESP32 GPIO | KSZ8091側 | 備考 |
|---|---:|---|---|
| REF_CLK | GPIO0 | XI/REF_CLK | PHYからESP32への50 MHz入力 |
| MDC | GPIO23 | MDC | SMI管理クロック |
| MDIO | GPIO18 | MDIO | SMI管理データ |
| TXD0 | GPIO19 | TXD0 | ESP32固定RMII割当 |
| TXD1 | GPIO22 | TXD1 | ESP32固定RMII割当 |
| TX_EN | GPIO21 | TXEN | ESP32固定RMII割当 |
| RXD0 | GPIO25 | RXD0 | ESP32固定RMII割当 |
| RXD1 | GPIO26 | RXD1 | ESP32固定RMII割当 |
| CRS_DV | GPIO27 | CRS_DV | ESP32固定RMII割当 |
| INTRP | GPIO35 | INTRP | 入力専用、外部プルアップ必須 |

PHYアドレスは0を標準とします。GPIO35には内部プルアップがないため、KSZ8091のINTRPには外部プルアップを実装してください。現行ESP-IDF Ethernetドライバのリンク監視はMDIO pollingを使用し、INTRPは将来の低遅延診断・省電力対応用として予約しています。

GPIO0はブートストラップ端子でもあります。リセット解除時にPHYの50 MHz出力がESP32のブート条件を破らないことを実機で確認し、必要ならPHY RESET/クロック開始を遅延させてください。REF_CLKの配線は短く、連続GND面を参照し、必要に応じてPHY側にシリーズ終端抵抗ランドを設けます。

## USB

内蔵EMACを持つ従来ESP32にはネイティブUSB Deviceコントローラがありません。この標準構成ではUART0（GPIO1=TXD、GPIO3=RXD）へUSB–UARTブリッジ（CP2102N、FT231X等）を接続し、PCからCDC/COMポートとして利用します。通信条件は115200 bit/s、8 data bits、no parity、1 stop bitです。

USB VBUSから基板を給電する場合は電源ORing、逆流防止、最大電流を製品ごとに設計してください。自動書込み用DTR/RTS回路は任意で、運用中の不用意なリセットを避ける設計を推奨します。

## アプリケーション用GPIO

サンプルは論理channel 0～7をGPIO4、5、12、13、14、15、32、33へ割り当てます。GPIO12とGPIO15はストラップ端子のため、量産品では外付け回路がブート条件へ影響しないことを確認するか、製品別Device実装で別端子へ変更してください。

ADC/DACは製品ごとの校正、レンジ、単位、絶縁方式が異なるため、SCPI層は`double`値のみを定義し、実際のADC/DAC変換は`Device::set_analog/get_analog`へ実装します。
