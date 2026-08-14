# CIとArtifacts方針

音響カメラと同じく、push、pull request、手動実行で`Build and Verify`を起動し、検証と書込み用成果物を一つのworkflowで管理します。

- host-tests: SCPIパーサとDevice境界を通常のC++コンパイラで高速回帰試験
- firmware: 固定ESP-IDF containerでESP32 firmwareを再現ビルド
- artifact: bootloader、partition table、application、SHA-256 manifestを`esp32-programming-images-<commit>`として公開
- `permissions: contents: read`と`if-no-files-found: error`で権限・欠落をfail closedにする

Artifactのmanifestにcommit SHAを`release_id`として記録します。量産リリースでは、さらにESP-IDF version、sdkconfig digest、書込みoffset一覧、secure-boot署名情報を加えてください。
