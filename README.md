# ESP32-P4-ETH-OpENer

Waveshare ESP32-P4-ETH を EtherNet/IP™ アダプタ (PLC から見た I/O 機器) として動かす実験用ソフトです。外付け部品なしで、PLC やスキャナとの周期通信を試せます。

![GUI の I/O 画面](docs/images/gui-io.png)

- PLC と入力 16 バイト、出力 8 バイトを周期通信します。最短周期は 10 ms で、設定を変えると 1 ms まで短くできます。
- Exclusive Owner、Input Only、Listen Only の接続に対応します。
- Windows の GUI から USB 経由で入力値を変え、出力値と通信状態を確認できます。

同じ機能の [W6300-EVB-Pico2 版](https://github.com/fa-yoshinobu/W6300-EVB-Pico2-OpENer) もあります。GUI は共通で、そちらのリポジトリに入っています。

> [!WARNING]
> 学習・実験用です。ODVA 認証は受けていません。Vendor ID 65535 は仮の値です。実設備から切り離した LAN で使用してください。

## 用意するもの

- Waveshare ESP32-P4-ETH、USB Type-C ケーブル、LAN ケーブル
- Windows PC (GUI とテストプログラムに .NET 10 SDK、ビルドに ESP-IDF v6.1.1)

## 始め方

1. [ビルド手順](docs/build.md)に従ってファームウェアを作り、ボードに書き込みます。**チップのリビジョンによって設定が違います。** IP アドレスは既定で DHCP から取得します。固定にもできます。
2. ボードと PC を LAN でつなぎ、`ping <ボードの IP>` に応答することを確認します。IP アドレスは USB のログに `Ready at` と出ます。
3. [W6300-EVB-Pico2-OpENer](https://github.com/fa-yoshinobu/W6300-EVB-Pico2-OpENer) を取得し、そのルートで GUI を起動します。初回だけ COM ポートを選んで「接続」を押します。

   ```sh
   dotnet run --project gui
   ```

4. PLC がなくても、PC から周期通信を試せます。このリポジトリのルートで実行します。

   ```sh
   dotnet run --project pc -- <ボードの IP> 30 owner
   ```

5. PLC とつなぐときは [PLC の設定](docs/plc-setup.md)を参照してください。

## GUI の画面

I/O タブ (上の画像) では、入力値の変更と出力値の表示ができます。EIP ステータスタブでは、接続ごとの周期、実測の送受信回数、エラーの履歴を確認できます。

![GUI の EIP ステータス画面](docs/images/gui-status.png)

## 文書

| 知りたいこと | 文書 |
|---|---|
| ビルド、書き込み、設定の変更 | [docs/build.md](docs/build.md) |
| GUI の使い方、エラー表示の見方 | [W6300-EVB-Pico2-OpENer の docs/gui.md](https://github.com/fa-yoshinobu/W6300-EVB-Pico2-OpENer/blob/main/docs/gui.md) |
| PLC の設定値、EDS、データの並び | [docs/plc-setup.md](docs/plc-setup.md) |
| 内部のしくみ、I/O の追加方法 | [docs/design.md](docs/design.md) |
| 動作確認の手順 | [docs/testing.md](docs/testing.md) |
| 確認済みの内容と未確認の内容 | [docs/test-results.md](docs/test-results.md) |

## フォルダ構成

| 場所 | 内容 |
|---|---|
| `main/` | ファームウェア |
| `config/` | ビルド時に選ぶ設定 (チップのリビジョン、固定 IP、タイマ) |
| `eds/` | PLC の設定ツールに登録する EDS ファイル |
| `pc/` | PC から通信するテストプログラム |
| `tests/` | ボードなしで行う PC 上のテスト |
| `docs/` | 文書 |
| `cmake/` | ビルド用の部品 |
| `upstream/OpENer/` | EtherNet/IP スタック [OpENer](https://github.com/EIPStackGroup/OpENer) (変更なし) |
| `notices/` | 使用しているソフトのライセンス |

ルートの `sdkconfig.defaults` は、すべての構成に共通の ESP-IDF の設定です。

## 対象外の機能

外付け I/O、DLR、CIP Sync、CIP Safety、スキャナ機能、CIP Reset、CIP 経由の IP 設定の保存には対応しません。

## ライセンス

自作部分は [BSD-2-Clause](LICENSE) です。[OpENer](notices/OpENer-license.txt) と [ESP-IDF (Apache-2.0)](notices/ESP-IDF-LICENSE) のライセンスを同梱しています。製品への実装や商標の使用については、[ODVA](https://www.odva.org/) の Terms of Usage Agreement を確認してください。

EtherNet/IP™ is a trademark of ODVA, Inc.
