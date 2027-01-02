# チャイム通知リスナー（C++ 版）

Pico W が送信する IPv4 UDP マルチキャスト通知を Linux PC で受信し、送信元 IP アドレスとチャイムの種類を端末に表示します。[Python 版](../tools/listen.py)と同じ受信オプションを使えます。C++ 版は受信日時と種類をログにも記録します。メール通知が必要な場合は [Go 版](../listener-go/README.md)を使ってください。

## ビルドと起動

C++17 対応の g++、GNU Make、json-c の開発用ファイルが必要です。Debian / Ubuntu では次のコマンドで準備できます。

```sh
sudo apt install g++ make libjson-c-dev
```

[Pico W の Wi-Fi 設定](../tools/PICO_W.md)を済ませ、同じ LAN に接続した PC でリポジトリ直下から実行します。

```sh
cd listener-cpp
make CXXFLAGS="-O3 -std=c++17"
./listen
```

起動すると最初の行が表示されます。チャイムを鳴らすと、再送分を含む受信パケットごとに次のように表示されます。終了は Ctrl+C です。

```text
Listening on 239.255.42.99:5000
192.168.1.42 chime1
192.168.1.42 chime2
```

`chime1` は短い高音と低音の繰り返し、`chime2` は長い高音に続く低音です。音声の解析と同じ種類の通知の重複抑制は [Pico W 側](../README.md)で行います。

## 受信オプション

| 引数 | 既定値 | 用途 |
| --- | --- | --- |
| `--group` | `239.255.42.99` | Pico W の送信先マルチキャストアドレス |
| `--port` | `5000` | Pico W の送信先 UDP ポート（1〜65535） |
| `--interface` | `0.0.0.0` | 受信する PC の LAN 側 IPv4 アドレス。既定では OS が選択 |
| `-h`, `--help` | | 使用方法を表示して終了 |

送信先を変更した場合は、Pico W の設定に合わせます。複数のネットワークに接続している場合は、以下の `192.168.1.20` を PC 自身のアドレスに置き換えます。

```sh
./listen --group 239.255.42.100 --port 5001 --interface 192.168.1.20
```

## ログ

有効な通知を受信するたびに、PC のローカル時刻で `/tmp/chime-detector.log` に1行追記します。初回受信時にファイルを作成します。

```text
[2026-12-14,18:59:12] detected 'chime1'
[2026-12-14,19:01:35] detected 'chime2'
```

別の端末で `tail -F /tmp/chime-detector.log` を実行すると追記を確認できます。書き込みに失敗すると標準エラーに表示し、受信を続けます。`/tmp` のファイルは再起動や自動清掃で削除されることがあります。

## インストール（任意）

ビルド後に `listener-cpp` で以下を実行します。

```sh
mkdir -p ~/.local/bin
make install
~/.local/bin/listen
```

`make uninstall` でインストールした実行ファイルを削除できます。
