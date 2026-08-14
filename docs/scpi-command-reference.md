# SCPIコマンドリファレンス

コマンド終端はLFまたはCRLFです。複数コマンドは`;`で連結できます。channelは0始まりです。

| コマンド | 機能 | 例 |
|---|---|---|
| `*IDN?` | 製造者、model、serial、revision | `*IDN?` |
| `*CLS` | エラー状態をクリア | `*CLS` |
| `*OPC?` | 同期完了（常に1） | `*OPC?` |
| `SYSTem:ERRor?` | 直近エラーを取得してクリア | `SYST:ERR?` |
| `GPIO:DIRection ch,IN|OUT` | GPIO方向 | `GPIO:DIR 0,OUT` |
| `GPIO:POLarity ch,NORMal|INVerted` | 論理値と物理H/Lの対応 | `GPIO:POL 0,INV` |
| `GPIO:OUTput ch,0|1|LOW|HIGH` | 論理出力 | `GPIO:OUT 0,HIGH` |
| `GPIO:INPut? ch` | 論理入力 | `GPIO:IN? 0` |
| `DATA:INT32 ch,value` / `?` | signed 32-bit値 | `DATA:INT32 0,-42` |
| `DATA:UINT32 ch,value` / `?` | unsigned 32-bit値 | `DATA:UINT32 0,0xFFFFFFFF` |
| `ANALog:VALue ch,value` / `?` | アナログ工学値（double） | `ANAL:VALUE 0,2.5` |

省略形は表中の大文字部分です。GPIO polarityが`INV`の場合、論理1は物理Low、論理0は物理Highになります。読み出しも同じ規則で論理値へ戻します。

## パーサから実行される製品コード

`main/app_main.cpp`の`Esp32Device`が実行例です。たとえば`GPIO:OUT 0,HIGH`は次の順に処理されます。

1. TCPまたはUARTのline framingが文字列を`ScpiEngine::execute`へ渡す。
2. パーサがchannelと論理値を型検証する。
3. `Device::gpio_write(0, true)`を呼ぶ。
4. `Esp32Device`が設定済みpolarityを反映し、ESP-IDFの`gpio_set_level`を呼ぶ。

`DATA:*`の配列は受け渡し例としてRAMを使用しています。実製品ではFPGAレジスタ、FreeRTOS queue、制御パラメータ等へ置き換えてください。`ANALOG:VALUE`も同様に、校正済み工学値とADC/DAC raw codeの変換をDevice層へ実装します。
