# LXI/VXI-11検証計画

## 目的

LXI 1.6.2適合に向けた証跡を、ホスト、ESP32 + KSZ8091実機、VISA相互運用、正式適合試験の4段階で収集します。現時点でEspressif実機は接続されていないため、Stage 1だけを実行対象とします。

試験対象は、担当者が明示したhostname、IP address、COM portだけを使用します。MAC OUIやLAN内port scanから対象機器を推測しません。

## Stage 1: hardware-independent

| ID | 試験 | 合格条件 | 証跡 |
|---|---|---|---|
| HOST-001 | C++ SCPI regression | 全test pass | CI log |
| HOST-002 | C++ ONC RPC/VXI-11 regression | framing、XDR、Port Mapper、Core、Async testがpass | CI log |
| HOST-003 | VISA smoke harness unit test | read-only/write-restore/mock異常testがpass | CI log |
| HOST-004 | ESP-IDF 5.5.1 build | warning/errorなくbuild、全programming image生成 | GitHub Actions artifact |
| DOC-001 | LXI gap review | [適合マトリクス](lxi-compliance-matrix.md)の各項目に状態と次工程がある | review記録 |

ホスト試験:

```sh
cmake -S tests -B build-host
cmake --build build-host
ctest --test-dir build-host --output-on-failure
python -m unittest discover -s tests -p "test_visa_smoke.py" -v
```

## Stage 2: ESP32 + KSZ8091 hardware

| ID | 試験 | 合格条件 | 主な証跡 |
|---|---|---|---|
| HW-001 | GPIO0 boot strap | power cycle/resetを反復して常にapplication boot | UART log、回数、条件 |
| HW-002 | REF_CLK | GPIO0で50 MHz、duty/jitter/levelがESP32/PHY設計条件内 | oscilloscope capture |
| HW-003 | RMII/auto-negotiation | 10/100 Mbps partnerでlinkし通信可能 | switch status、packet capture |
| HW-004 | DHCP | 必要optionを要求し、lease更新後の値を反映 | DHCP packet capture |
| HW-005 | DHCPなし | Dynamic Link-Local addressを取得して重複回避 | address/log/packet capture |
| HW-006 | cable断復帰 | cable抜去・再接続後にWeb、SCPI、VXI-11、mDNSが復帰 | timestamp付きlog |
| HW-007 | mDNS/DNS-SD | hostname conflict、service conflict、TXT record、disable/enableが規定どおり | DNS-SD capture |
| HW-008 | LCI | protected操作後に全規定network設定が復元し自動再起動 | before/after設定 |
| HW-009 | HTTPS/Web/API | 443、`/lxi`、Welcome/LAN config、Identification API、認証が合格 | browser/API capture |
| HW-010 | endurance | 連続72時間でlink loss、socket leak、reset、SCPI errorなし | monitoring log |

## Stage 3: VISA/VXI-11 interoperability

PCへNI-VISAまたはKeysight IO Libraries SuiteとPyVISAを導入します。対象resourceは担当者が明示した値を使用します。

read-only試験:

```sh
python scripts/visa_smoke.py \
  --resource "TCPIP0::cii-esp32.local::inst0::INSTR" \
  --json-out evidence/visa/ni-visa-read-only.json
```

RAM上のsample registerを一時変更して元へ戻す試験:

```sh
python scripts/visa_smoke.py \
  --resource "TCPIP0::cii-esp32.local::inst0::INSTR" \
  --write-checks \
  --json-out evidence/visa/ni-visa-write-restore.json
```

同じ試験をNI-VISAとKeysight VISAで個別に実施し、JSONの`visa_library`で使用libraryを確認します。

| ID | 試験 | 合格条件 |
|---|---|---|
| VXI-001 | UDP broadcast discovery | Port Mapper/NULL応答が1秒以内 |
| VXI-002 | resource open | `TCPIP0::<host>::inst0::INSTR`をopenできる |
| VXI-003 | identity | `*IDN?`が4つの非empty fieldを返す |
| VXI-004 | common query | `*OPC?`と`SYST:ERR?`が期待値を返す |
| VXI-005 | typed round trip | int32/uint32/analogの境界sampleが一致し、元の値へ復元 |
| VXI-006 | session semantics | close、再接続、lock/unlock、abortが正常 |
| VXI-007 | fault recovery | cable断、device reset、client timeout後に再接続可能 |

GPIO出力を変更する試験はこのスクリプトに含めません。GPIO試験は負荷回路、許容電圧、safe stateを確認した製品別手順で実行します。

## Stage 4: formal conformance

LXI 1.6の正式試験は、最新Conformance Policyに従ってTSEP Kerberos Test SuiteまたはLXI認定test houseを使用します。旧LXI Conformance Test Suiteは1.6の正式試験対象ではありません。

開始条件:

- Core matrixの全RULEが実装済みかつ実機合格
- 宣言するExtended Functionの全RULEが合格
- IVI driver、製品documentation、Web Functional Declarationが完成
- LXI Consortium membership、試験設備またはtest house日程を確保

正式試験結果、application、packet capture、firmware artifact SHA-256、hardware revision、serial numberを同じrelease recordへ紐付けます。
