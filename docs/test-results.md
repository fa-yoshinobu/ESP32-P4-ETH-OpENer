# 検証記録

新しい結果を先に載せています。手順は [testing.md](testing.md) を参照してください。

## 実機確認 (2026-12-23)

ESP32-P4 Rev 3.2、Flash 32 MB のボードを PC と直結し、ESP-IDF v6.1.1、固定 IP、OpENer タイマ 10 ms、`config/sdkconfig.rev3` で確認しました。

| 項目 | 結果 |
|---|---|
| リンクと ping | 100 Mbps、1 ms 未満 |
| `explicit.py --write` | GUI を接続したまま 263 回中 263 回成功 |
| EEIP.NET Owner、RPI 20 ms | 30 秒成功 |
| 3 種類の同時接続 | マルチキャストの Owner、Input Only、Listen Only を 1 台の PC から同時に開き、6 秒間で各 300 回受信、欠落 0 |
| 生成元の切断 | Owner の切断後は Input Only が送信を継続。Input Only も切断すると Listen Only が終了 |
| 二重の Owner | 0x0106 で拒否し、GUI の履歴に表示 |
| 強制終了 | Owner のプロセスを強制終了し、タイムアウトの記録と再接続に成功 |
| 入力の固定 | GUI で固定した値を Explicit で受信 |

### 1 ms タイマと速度優先の設定

OpENer タイマ 1 ms、RPI 1 ms の Owner で、T→O の送信間隔を PC 側のパケットキャプチャから求めました。USB-LAN アダプタと PC の時刻のばらつきを含みます。高負荷は、GUI を接続し、4 本の Explicit 通信 (合計で毎秒およそ 3,000~3,800 要求) を重ねた状態です。各版 10 秒を 2 回測り、シーケンス番号の欠番は全条件でゼロでした。

| 設定 | 高負荷での平均間隔 (1 回目 / 2 回目) |
|---|---:|
| デバッグ向け最適化、コア固定なし | 1.254 / 1.252 ms |
| `-O2` | 1.093 / 1.093 ms |
| `-O2`、lwIP と Ethernet タスクを Core 0 に固定 | 1.045 / 1.044 ms |

3 番目を既定にしました。負荷がない状態では、3 つの差は測定のばらつきと同程度でした。既定にした版では、負荷なしの 30 秒間で 31,603 回受信、欠落 0、平均 1.014 ms、99 パーセンタイル 1.873 ms、最大 2.169 ms です。

### 30 分連続運転

OpENer タイマ 1 ms、RPI 1 ms の Owner で、PC と直結して 30 分間通信しました。出力値を毎回変え、別の接続で 1 秒ごとに Explicit の読み出しを行いました。間隔は PC のプログラムで測ったため、PC 側の遅れを含みます。

| 項目 | 結果 |
|---|---|
| ボード → PC の受信 | 1,775,202 回、欠落 0、順序の入れ替わり 0 |
| 受信間隔 | 平均 1.014 ms、最大 9.05 ms。2.5 ms 超は 36 回、うち 5 ms 超は 7 回 |
| 折り返し値 | 異常 0 |
| Explicit 読み出し | 1,789 回、エラー 0、最大 1.71 ms |
| 空きヒープ | 開始時 492,616 B、終了時 492,996 B。起動後の最小値は 489,308 B のまま変化なし |
| 再起動 | なし |

周期通信に使っていない TCP セッションは、OpENer が 120 秒で閉じます。周期通信はその後も続きました。終了時の Forward Close はこのため応答がなく、正常な動作です。

この運転で、出力値が 1 ms ごとに変わると、出力値のログが UART を埋めて GUI が応答を受け取れなくなる不具合が見つかりました。ログを 0.1 秒に 1 回までに抑えた後、同じ条件の約 1 分間で GUI 用の要求 522 回すべてに応答し (最長 9 ms)、周期通信は 63,704 回受信、欠落 0、平均 1.006 ms、99 パーセンタイル 1.101 ms、最大 2.466 ms でした。30 分連続運転は、この修正の前の版で行いました。

DHCP、ケーブルの抜き差し、別の PC や PLC からの接続、1 時間以上の連続運転は実機では未確認です。

## PC 上の試験 (初版)

対象は OpENer fb90c9918081c184b1876ce0c893168cf8b5653c、ESP-IDF v6.1.1、Windows 上の MinGW-w64、Python 3.13 と .NET 10 です。ボードは接続していません。

| 試験 | 結果 |
|---|---|
| ESP32-P4 ビルド | DHCP 0x6c1e0 B、固定 IP 0x6cc80 B。両方ともリンク成功 |
| 仮想 I/O | 8 B エコー、長さ不正、ログ重複抑制、温度の符号・取得失敗、秒数の折り返し、カウンタの 65536 到達を確認 |
| EDS | 機器情報、サイズ、接続パスのソース照合に合格。EDS インポートは未確認 |
| PC の List Identity | 127.0.0.2 宛てに P4 Virtual IO が応答 |
| PC の Explicit | 接続型・非接続型で Vendor ID 65535。Output 150 に書いた 0123456789abcdef が Input 100 から読めた |
| PC の EEIP.NET | Owner の Forward Open と 3 秒間の折り返し成功例あり。値 1、2、3 に対してカウンタ 57、110、164。同一 PC 上の再実行では受信ゼロの回もあり、原因未確定 |
| PC の Python 周期試験 | UDP 停止で timeout、新規 TCP セッションから再接続、正常切断・再接続、Input Only を確認。各区間で照合したフレーム数は順に 79、75、79、79。各区間内でカウンタ欠番なし |
| マルチキャスト | Listen Only と複数スキャナの共存は未確認 |

## PC での再現

リポジトリのルートから実行します。下記の gcc は MinGW-w64 です。先に `python -m pip install -r pc/requirements.txt` を実行してください。

```powershell
python tests/check_eds.py
gcc -std=c11 -Imain tests/virtual.c main/virtual_io.c -o build-virtual.exe
./build-virtual.exe
./tests/host.ps1
./build-host/adapter.exe
```

別のターミナルで順に実行します。終了時はホスト側で Ctrl+C を押します。

```powershell
python pc/explicit.py 127.0.0.2 --write
python tests/cyclic.py
dotnet run --project pc -- 127.0.0.2 3 owner
```

ホストは main/application.c、main/virtual_io.c と上流の MinGW ポートを使用し、温度を 25 ℃、時刻を Windows の起動後時間で代用します。tests/loopback.h で待ち受けをループバック内に限定し、ブロードキャスト用ソケットを 127.0.0.3 に割り当てます。実機用の main/adapter.c、main/port.c、main/io_platform.c は PC では実行されません。

Python の周期試験は送受信 IP を分けて UDP 2222 を使い、最初の接続では TCP を維持したまま UDP の送信だけを止めます。タイムアウト後にサーバーがセッションを終了するため、新規セッションで再開します。サーバー側の ready timeout と ready connected も確認してください。Windows のスケジューリングで周期にばらつきがあり、PC 試験の受信数から実機の周期精度は判断できません。

EEIP 1.6.0.26419 は .NET Framework 向けのため、.NET 10 ビルド時に NU1701 が出ます。同一 PC での EEIP.NET の受信は再現性に課題があります。実機では PC とボードを分けて再試験してください。

## 10 ms／1 ms の周期試験

MinGW-w64、CMake、pycomm3 を準備し、リポジトリのルートから実行します。試験スクリプトが対応する PC アダプタを起動し、ローカル UDP ソケットで測定します。先に起動したホスト試験用アダプタがある場合は停止してください。

```powershell
python -m pip install -r pc/requirements.txt
./tests/host.ps1 -TickMs 10
./tests/host.ps1 -TickMs 1
python tests/rpi.py --tick-ms 10 --rpi-ms 1
python tests/rpi.py --tick-ms 1 --rpi-ms 1 --seconds 10
```

同じ 1 ms の RPI を要求して、実際の UDP 送信間隔が選択したタイマ設定に従うことを確認します。Forward Open の応答にある周期、Assembly の折り返し、シーケンス番号、受信間隔を検証します。Windows 上のループバック測定であり、実機の周期や最大ジッターは未確認です。

### 切り替えの検証結果

ESP-IDF v6.1.1・DHCPで両設定をビルドし、コンパイラが生成ヘッダを上流の設定より先に読むことと、生成 EDS の最小 RPI が 10 ms／1 ms と一致することを確認しました。

| タイマ | バイナリの SHA-256 | PC での 10 秒間の受信数 | 受信間隔の中央値 | 最大間隔 |
|---|---|---:|---:|---:|
| 10 ms | `d3e7d6485d0ec2ca26121d841c61c13667f33095c5c44abc4d2ad6b92a74365f` | 999 | 10.031 ms | 11.960 ms |
| 1 ms | `bc8831ef3507514460b09548fb7212d09f7cf9cb1b9de48a23cc18fb4e4477c9` | 9,832 | 1.002 ms | 4.415 ms |

両試験で要求 RPI は 1 ms、シーケンス番号の欠番はゼロでした。到着間隔の遅れにより、10 秒で受信したパケット数は公称周期から計算した数を下回る場合があります。
