# 内部のしくみ

## 構成

```text
PLC / スキャナ
    │ Ethernet
IP101GRI (PHY) ── ESP32-P4 の Ethernet MAC
                        │
      Core 0   Ethernet の受信 → lwIP (TCP/IP)
                        │ BSD ソケット
      Core 1   OpENer (EtherNet/IP、10 ms タイマ)
                        │ io_hal.h
                   仮想 I/O ── 折り返し・カウンタ・温度・稼働時間
                        │
      Core 0   GUI との通信・ログ ── UART ── CH343P ── USB
```

EtherNet/IP の処理を Core 1 に分け、通信が混んだときの遅れを減らしています。

| タスク | コア | 優先度 |
|---|---:|---:|
| lwIP | 0 | 18 |
| Ethernet の受信 | 0 | 15 |
| OpENer | 1 | 12 |
| ログ | 0 | 3 |
| GUI との通信 | 0 | 2 |

| ファイル (`main/`) | 役割 |
|---|---|
| `adapter.c` | 起動、Ethernet と IP の設定、OpENer のループ |
| `application.c` | Assembly と接続の登録、OpENer からの通知 |
| `virtual_io.c` | 入力データの作成、GUI による値の固定 |
| `io_platform.c` | 温度、ログなど基板に依存する処理 |
| `serial_io.c` | GUI との通信 |
| `eip_status.c` | 接続状態とエラー履歴の収集 |
| `port.c` | OpENer と ESP-IDF の違いの吸収 |

- 出力値のログは 0.1 秒に 1 回までです。その間の変化は記録しません。GUI と同じ UART を使うので、ログで埋まるのを防ぐためです。
- ログは最大 32 件をためます。満杯のときは通信を優先し、ログを捨てます。
- 1 分ごとの `stats` に、空きヒープ、起動してからの最小値、捨てたログの数を出します。
- 接続状態の収集では、OpENer の関数をリンク時に差し替えます (`--wrap`)。`upstream/OpENer` は変更しません。
- IP アドレスが変わると、再起動してソケットを開き直します。
- シリアル番号は MAC アドレスの下位 32 ビットです。

## ハードウェア

| 信号 | GPIO |
|---|---|
| RMII 基準クロック (外部から入力) | 50 |
| PHY RESET | 51 |
| MDC / MDIO | 31 / 52 |
| TX_EN、TXD0、TXD1 | 49、34、35 |
| CRS_DV、RXD0、RXD1 | 28、29、30 |

PHY の IP101GRI は、ESP-IDF の汎用ドライバでアドレスを自動検出します。Flash は 32 MB です。PSRAM は使いません。

資料: [回路図](https://files.waveshare.com/wiki/ESP32-P4-ETH/ESP32-P4-ETH-datasheet.pdf) · [Waveshare の Wiki](https://www.waveshare.com/wiki/ESP32-P4-ETH)。Waveshare のサンプルコードは使っていません。

## I/O を追加する

[main/io_hal.h](../main/io_hal.h) の 4 つの関数を `main/board_io.c` に実装し、ビルド時に指定します。

```sh
idf.py -D P4_IO_BACKEND=board_io.c build
```

- 関数は OpENer の処理の中から呼ばれます。時間のかかる転送は別のタスクで行ってください。
- データは関数の中でコピーし、ポインタを保持しないでください。
- 切断、タイムアウト、IDLE のときの出力は、追加する側で決めてください。
- GUI は仮想 I/O 専用です。差し替えると使えません。

設定は CMake のキャッシュに残ります。元に戻すには `idf.py fullclean` の後にビルドします。
