# チャイム通知リスナー（Go 版）

Pico W から IPv4 UDP マルチキャストで通知を受け取ると、1 件につき 1 通のメールを送信します。PC での受信確認とログ記録だけなら [C++ 版](../listener-cpp/README.md)を使ってください。

## 準備

[Pico W の Wi-Fi 設定](../tools/PICO_W.md)を済ませ、同じ LAN に接続した PC に Go 1.27.5 以上を用意します。メール送信には接続時から TLS を使う SMTP サーバー（暗黙の TLS、通常はポート 465）と PLAIN 認証を使います。STARTTLS には対応していません。

リポジトリ内の `mailaccount.ini` は Git の追跡対象です。実際の認証情報はリポジトリ外の `~/.config/chime-detector/mailaccount.ini` に保存し、所有者だけが読み書きできるようにします。

```sh
mkdir -p "$HOME/.config/chime-detector"
touch "$HOME/.config/chime-detector/mailaccount.ini"
chmod 600 "$HOME/.config/chime-detector/mailaccount.ini"
```

ファイルをエディタで開き、以下の 4 項目を契約先の設定に合わせて記入します。セクション名は不要です。

```ini
host=smtp.example.com
port=465
username=sender@example.com
password=YOUR_SMTP_PASSWORD
```

## ビルドと起動

リポジトリ直下から実行します。送信元と宛先は実際のアドレスに置き換えてください。

```sh
cd listener-go
make main
./main -config "$HOME/.config/chime-detector/mailaccount.ini" \
  -from sender@example.com -to recipient@example.com
```

`Listening on 239.255.42.99:5000` が表示されたら待ち受け中です。SMTP への接続は通知を受信した時点で行います。終了は Ctrl+C です。

| 引数 | 既定値 | 用途 |
| --- | --- | --- |
| `-from` | 必須 | 送信元メールアドレス |
| `-to` | 必須 | 宛先メールアドレス 1 件 |
| `-config` | `mailaccount.ini` | SMTP 設定ファイル（相対パスは起動ディレクトリ基準） |
| `-group` | `239.255.42.99` | 受信するマルチキャスト IPv4 アドレス |
| `-port` | `5000` | 受信 UDP ポート。設定ファイルの SMTP ポートとは別です |
| `-interface` | `0.0.0.0` | 受信に使う PC 側の IPv4 アドレス。既定では OS が選択します |

## 通知内容と送信失敗時の動作

受信すると送信元 IP と種類を標準エラーに記録します。件名は `Chime detected: chime1` または `Chime detected: chime2` です。本文は種類、送信元 IP、PC での受信日時を含む JSON です。

```json
{"event":"chime1","source_ip":"192.168.1.42","received_at":"2026-12-30T09:15:00+09:00"}
```

同じ種類の連続通知は Pico W 側で抑制します。Go 版は送信元を認証しないため、信頼できる LAN で使用してください。

一時的な通信エラーや SMTP の 4xx 応答では、1 秒後、さらに 2 秒後に再試行します。送信は初回を含めて最大 3 回です。メール本文の送信後に受理されたか分からない場合は、重複を避けるため再送しません。

送信待ちはメモリ上に最大 64 件保持します。満杯のときは新着分のメールを破棄し、標準エラーに記録します。終了時に未送信分は保存されません。
