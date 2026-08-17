# アーキテクチャ

```text
PC/VISA or application
  ├─ Ethernet: DHCP → TCP/5025 ─┐
  ├─ VXI-11: Port Mapper → Core ─┤
  └─ USB CDC: USB-UART → UART0 ─┼─ framing ─ ScpiEngine ─ Device adapter ─ GPIO/ADC/DAC/product logic
                                └─ shared mutex

Ethernet management: HTTP/80 identification + mDNS (_scpi-raw._tcp, _lxi._tcp)
```

`ScpiEngine`はESP-IDFから独立したC++17コードです。製品固有処理は`Device`インタフェースへ閉じ込め、EthernetとUSBは同じインスタンスを排他実行します。これにより、将来の製品ではGPIO割当やADC/DACドライバだけを差し替えられます。

`RpcDispatcher`もsocketおよびESP-IDFから分離しています。ONC RPC/XDRのdecode、Port Mapper、VXI-11 procedure、TCP record framingをホスト上でバイナリ回帰試験し、ESP32側はTCP/UDP socketとdispatcherの接続だけを担当します。

## LXI適合範囲

製品化の設計基準はLXI Device Specification 2023 Revision 1.6.2です。現行実装は規格適合前の開発ベースラインであり、LXI適合または認証済みとは表明しません。詳細な状態と実装順序は[LXI 1.6.2適合ギャップマトリクス](lxi-compliance-matrix.md)を参照してください。

この初版はPC接続の共通化に必要な最小サービスを実装します。

- DHCPによるIPv4設定
- Web識別ページ
- mDNSによるSCPI raw socketとLXIサービス広告
- VXI-11 CoreによるVISA `INSTR` resource接続
- IEEE 488.2共通コマンドの一部（`*IDN?`, `*CLS`, `*OPC?`）
- SCPIエラー照会

正式なLXI認証を目指す製品では、LAN Configuration Initialize、HTTPS、必須Web/API項目、識別LED、IPv4設定、mDNS TXT record、IVI driverを追加し、宣言するExtended Functionを個別に適合させます。LXI 1.6の正式試験は最新Conformance Policyに従ってTSEP Kerberosまたは認定test houseで実施します。

## 製品化時の拡張点

1. NVSにhostname、静的IPv4、製造者、model、serial、firmware revisionを保存する。
2. `Esp32Device`を製品固有クラスへ置換し、入出力レンジ、校正、単位、保護処理を実装する。
3. SCPI status byte、event/status register、操作完了同期とコマンドキューを実装する。
4. 認証、ファームウェア署名、secure boot、flash encryptionを製品リスクに応じて有効化する。
5. mDNSだけに依存しないVISA互換プロトコルを追加する。
