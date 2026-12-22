# ビルドと書き込み

## 準備

[ESP-IDF v6.1.1](https://github.com/espressif/esp-idf/releases/tag/v6.1.1) の esp32p4 用ツールを導入します。以下のコマンドは ESP-IDF のターミナルで実行します。

Windows では ESP-IDF とツールを短いパスに置いてください。パスが長すぎるとビルドに失敗することがあります。導入とビルドには PowerShell かコマンドプロンプトを使います (Git Bash は ESP-IDF が対応していません)。

```sh
git clone --recursive https://github.com/fa-yoshinobu/ESP32-P4-ETH-OpENer.git
cd ESP32-P4-ETH-OpENer
```

取得済みのフォルダでは `git submodule update --init --recursive` を実行します。

## 1. チップのリビジョンを確認する

ESP32-P4 はリビジョン 3 の前後で設定が違います。合わない設定では起動しません。USB を CH343P 側の Type-C につなぎ、COM ポートを指定して確認します。

```sh
python -m esptool --port COM7 chip-id
```

## 2. ビルドする

**リビジョン 3 以降** (`revision v3.x`)

```sh
idf.py -B build -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;config/sdkconfig.rev3" build
```

**リビジョン 3 未満**

```sh
idf.py -B build build
```

## 3. 書き込む

```sh
idf.py -B build -p COM7 flash monitor
```

正常に起動すると、ログに `Ready at <IP>` が出ます。自動で書き込みに入らない場合は、BOOT を押しながら RESET を押し、BOOT を離します。GUI を使うときはモニタを終了してください。

## 設定の変更

`SDKCONFIG_DEFAULTS` に設定ファイルを `;` でつないで追加します。

| 目的 | 追加するファイル |
|---|---|
| リビジョン 3 以降のチップ | `config/sdkconfig.rev3` |
| 固定 IP | `config/sdkconfig.static` |
| タイマ 1 ms | `config/sdkconfig.1ms` |

リビジョン 3 以降のチップで、固定 IP とタイマ 1 ms を使う例です。

```sh
idf.py -B build-1ms -D SDKCONFIG=build-1ms/sdkconfig -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;config/sdkconfig.rev3;config/sdkconfig.static;config/sdkconfig.1ms" build
```

> [!IMPORTANT]
> `SDKCONFIG_DEFAULTS` は、`sdkconfig` を新しく作るときだけ使われます。設定を変えるときは、例のように `-B` と `SDKCONFIG` で別のフォルダを指定するか、`idf.py menuconfig` で変更してください。

### 固定 IP のアドレス

`config/sdkconfig.static` の 4 行を、使う LAN に合わせて書き換えます。既定は 192.168.10.50/24 です。PC は同じサブネットの別のアドレスにします。

### 通信タイマ

タイマは PLC と通信できる最短の周期 (RPI) を決めます。既定は 10 ms です。1 ms にした場合は、ビルドフォルダに生成される EDS (`build-1ms/P4-Virtual-IO.eds`) を PLC に登録してください。

1 ms でも間隔は一定ではなく、2 ms 程度まで開くことがあります。[測定結果](test-results.md)を参照してください。
