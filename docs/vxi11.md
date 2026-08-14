# VXI-11 Core実装

## 接続

VISA resourceは次の形式です。

```text
TCPIP0::cii-esp32.local::inst0::INSTR
```

IP addressを直接指定する場合:

```text
TCPIP0::192.168.1.100::inst0::INSTR
```

VISA clientはPort MapperへVXI-11 programのportを問い合わせ、Core linkを作成した後、SCPI program messageを`device_write`、応答を`device_read`で転送します。`inst0`以外の空でないdevice nameも現状は同じSCPI deviceへ接続されます。

## Network service

| Service | Program | Version | Transport/port |
|---|---:|---:|---|
| ONC RPC Port Mapper | `100000` | 2 | TCP/111、UDP/111 |
| VXI-11 Core | `0x0607AF` | 1 | TCP/4000 |
| VXI-11 Async | `0x0607B0` | 1 | TCP/4001 |

TCP RPCはRFC 5531のRecord Marking Standardに従い、複数fragmentと同一TCP segment内の複数recordを処理します。RPC credential/verifierは`AUTH_NONE`を標準とし、入力recordは64 KiB、VXI-11 write bufferは16 KiB、1回の推奨受信sizeは`create_link`応答で1024 bytesを通知します。

## 対応procedure

| Procedure | 番号 | 状態 |
|---|---:|---|
| `create_link` | 10 | 対応 |
| `device_write` | 11 | 対応。`END`まで分割writeを結合 |
| `device_read` | 12 | 対応。request count、term char、END reason |
| `device_readstb` | 13 | 対応。応答待ちをMAV bitへ反映 |
| `device_trigger` | 14 | 成功応答（製品hookは未実装） |
| `device_clear` | 15 | write/read bufferを破棄 |
| `device_remote` / `device_local` | 16 / 17 | 成功応答（製品hookは未実装） |
| `device_lock` / `device_unlock` | 18 / 19 | link内lock状態に対応 |
| `device_enable_srq` | 20 | `operation not supported` |
| `device_docmd` | 22 | `operation not supported` |
| `destroy_link` | 23 | 対応 |
| `create_intr_chan` / `destroy_intr_chan` | 25 / 26 | `operation not supported` |
| Async `device_abort` | 1 | 対応。安全な同期完了応答 |

現状のabortは実行中hardware処理のcancel hookを持たず、RPC要求を正常終了させます。長時間動作を追加する製品では、SCPI実行queueへcancel tokenを伝搬してください。

## 相互運用試験

1. DHCPでaddressを取得し、PCからdeviceへpingできることを確認する。
2. firewallでTCP/UDP 111、TCP 4000/4001を許可する。
3. NI MAXまたはKeysight Connection ExpertでVXI-11 resourceを追加する。
4. `*IDN?`を送信し、`OpenAI,CII-ESP32,00000001,0.1.0`を確認する。
5. `GPIO:DIR 0,OUT;GPIO:OUT 0,HIGH;*OPC?`で複数SCPI commandと応答を確認する。
6. link切断、Ethernet cable抜去、DHCP lease更新後の再接続を確認する。

## セキュリティ

VXI-11およびAUTH_NONEのONC RPCは認証、暗号化、access controlを提供しません。信頼できる計測LAN内だけで使用し、外部networkへ直接公開しないでください。製品化時はnetwork segmentation、firewall、service無効化設定、監査logを検討します。
