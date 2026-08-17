# LXI 1.6.2適合ギャップマトリクス

## 基準と宣言方針

新規開発品の設計基準を **LXI Device Specification 2023 Revision 1.6.2（2026-04-04）** に固定します。VXI-11を製品機能として残すため、将来の適合対象には **LXI VXI-11 Discovery and Identification Extended Function Revision 1.1** も含めます。

本リポジトリは現時点では開発ベースラインであり、LXI適合製品、認証済み製品、またはExtended Function適合実装を表明しません。LXIロゴや適合表現は、対象製品が規定試験と承認を完了するまで製品画面・筐体・販促物へ追加しません。

一次資料:

- [LXI 1.6 specification set](https://public.lxistandard.org/specifications/LXI_1.6_Specifications/VersionInfo.html)
- [LXI Device Specification 2023 Revision 1.6.2](https://public.lxistandard.org/specifications/LXI_1.6_Specifications/LXI_Device_Specification_1.6.2_2026-04-02.pdf)
- [LXI 1.6 Test Procedures](https://public.lxistandard.org/specifications/LXI_1.6_Specifications/LXI_TestProcedures_1.6_2025-11-07.pdf)
- [LXI VXI-11 Discovery and Identification Revision 1.1](https://public.lxistandard.org/specifications/LXI_1.6_Specifications/LXI_VXI-11_Discovery_and_Identification_Extended_Function_1.1_2023-06-26.pdf)
- [LXI conformance policy and test-suite guidance](https://lxistandard.org/lxi-conformance/)

この文書は実装計画用のカテゴリ別マトリクスです。規格本文の全RULEを置き換えるものではなく、最終判定にはRevision 1.6.2の全RULE、該当Extended Function、最新Interpretations、Test Proceduresを使用します。

## 状態

- `実装済み`: コード上で確認済み。適合判定には実機試験が別途必要。
- `一部`: 基本機能はあるが、必須設定・表示・永続化・異常処理などが不足。
- `未実装`: 現行コードに該当機能がない。
- `実機待ち`: 設計またはコードはあるが、KSZ8091搭載実機で未確認。
- `外部試験`: 会員資格、指定試験設備、試験機関または正式CTSが必要。

## Core requirements

| 領域 | 主な規則 | 現状 | 状態 | 次の実装・証跡 |
|---|---|---|---|---|
| 適合宣言 | 1.4.4–1.4.7 | 対象版を本書で固定。製品上の宣言は行っていない | 一部 | 全RULE合格後にのみFunctional Declarationを追加 |
| LCI機構 | 2.4.5、8.13 | LAN RESET入力、保護時間、設定復元処理がない | 未実装 | 製品別GPIO/NVS設計、DHCP・AutoIP・ping・mDNSを規定状態へ復元 |
| 電源/LAN表示 | 2.5 | 製品筐体のPower/LAN Status Indicatorが未定義 | 未実装 | LED回路、識別動作、LAN fault表示を製品仕様へ追加 |
| Ethernet物理層 | 2.4.9、7.1 | ESP32 EMAC + KSZ8091 RMIIを定義 | 実機待ち | IEEE 802.3、100/10 Mbps、auto-negotiation、link状態を測定 |
| MAC表示 | 7.2 | Web/筐体にMAC address表示なし | 未実装 | Welcome pageと製品labelへ追加 |
| link監視 | 7.3、10.8 | ESP-IDF driverを起動するが、link変化の証跡なし | 実機待ち | cable断復帰、socket再接続、mDNS再広告を記録 |
| IPv4基本 | 8.1–8.5 | TCP/UDP/DHCPを利用。pingの設定UIはない | 一部 | ping既定有効、無効化、再有効化を実装・試験 |
| IPv4設定方式 | 8.6 | DHCPのみ | 未実装 | Automatic（DHCP + Dynamic Link-Local）とManualを実装 |
| DHCP lease | 8.6.3–8.6.7 | ESP-IDF既定clientへ依存し、要求option/更新時動作の証跡なし | 実機待ち | packet captureとlease失効・option変更試験 |
| Dynamic Link-Local/DAD | 8.6.10、8.7 | 未定義 | 未実装 | DHCP不在時AutoIP、重複address検出を実装・試験 |
| LAN fault | 8.10 | fault indicatorと診断情報がない | 未実装 | error判定、LED表示、Web statusを追加 |
| HTTPS | 9.1.4 | HTTP/80のみ | 未実装 | TLS/443を既定化。HTTPを残す場合はredirect/disable方針を定義 |
| `/lxi` alias | 9.1.7 | `/`のみ | 未実装 | HTTPS `GET /lxi`をWelcome pageへ接続 |
| Welcome page | 9.2 | modelと固定説明の一部のみ | 一部 | manufacturer、serial、description、LXI version、hostname、MAC、IP、firmware、VISA addressを動的表示 |
| Web identification | 9.3 | LAN indicatorを操作するIdentify機能なし | 未実装 | password不要の識別操作とLED patternを追加 |
| LAN configuration page | 9.4–9.5 | 設定画面なし | 未実装 | hostname、description、Automatic/Manual、IP、mask、gateway、DNS、mDNS設定を追加 |
| Web password | 9.8 | 設定画面自体がなく、credential管理なし | 未実装 | 設定変更を認証必須化。blank passwordは禁止 |
| Identification API | 10.2 | `GET /lxi/identification`なし | 未実装 | LXI API Extended Functionの共通method要件とschemaに従って実装 |
| mDNS hostname | 10.3、10.5–10.7 | 固定`cii-esp32.local`、既定有効 | 一部 | conflict解決試験、user設定、NVS永続化、disable/LCI復帰を追加 |
| `_http._tcp`/`_lxi._tcp` | 10.4.3 | `_lxi._tcp`のみ、TXT recordなし | 未実装 | 両service、必須TXT、同一instance name、port 443を広告 |
| `_scpi-raw._tcp` | 10.4.3.10 | service広告のみ、TXT recordなし | 一部 | IDN由来TXT recordを追加 |
| IVI driver | 6.1、6.2、11.1–11.2 | VXI-11 serverとSCPI例のみ。IVI Generation 2014/2026 driverなし | 未実装 | 製品別IVI driver、VISA resource受付、登録・文書化 |
| 正式適合試験 | Conformance policy | host unit testとFirmware CIのみ | 外部試験 | LXI 1.6はTSEP Kerberosまたは認定test houseで実施し、正式記録を保存 |

## VXI-11 Discovery and Identification Extended Function 1.1

| 領域 | 規則 | 現状 | 状態 | 次の実装・証跡 |
|---|---|---|---|---|
| broadcast discovery | 10.1、10.1.1 | UDP Port MapperとNULL procedureを実装 | 実機待ち | subnet broadcastへ1秒以内に応答することをpacket captureで確認 |
| `*IDN?` | 10.1.2 | 4 field応答を実装 | 実装済み | VISAスモークテストと実機証跡を保存 |
| Web declaration | 10.1.3.1 | 未宣言 | 未実装 | Core適合後、Welcome pageに正式なExtended Function名を表示 |
| Identification document | 10.1.4.1 | Function element/XML APIなし | 未実装 | FunctionNameとVersion `1.1`をIdentification responseへ追加 |
| `_vxi-11._tcp` | 10.1.5.1 | service広告のみ、TXT recordなし | 一部 | manufacturer/model/serial/firmware等のTXTを追加 |
| VISA interoperability | VXI-11/Core | host binary回帰試験済み | 実機待ち | NI-VISAとKeysight VISAの両方でresource open、query、close、再接続 |

Extended Functionを正式に宣言するまでは、Web/XML上に適合宣言を追加しません。開発中の`_vxi-11._tcp`広告は相互運用試験用です。

## 実装順序

1. 製品identity、NVS network model、LCI状態を設計する。
2. HTTPS/443、`/lxi`、Welcome/LAN configuration、Identification APIを実装する。
3. mDNS serviceとTXT recordを規格どおりに生成する。
4. Power/LAN/Identify/LCIの製品ハードウェア契約を固定する。
5. IVI driverを製品単位で用意する。
6. [実機検証計画](lxi-verification-plan.md)を実行し、Kerberosまたは認定test houseへ進む。
