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

同じディレクトリに `config.ini` を作成し、次の内容を記入します。

```ini
[logging]
path=/tmp/chime-detector.log

[mail]
send=mailaccount.ini
from=sender@example.com
to=recipient@example.com
```

`send` には絶対パスも指定できます。相対パスは `config.ini` のあるディレクトリを基準に解決します。`from`（送信元）と `to`（宛先）には実際のメールアドレスをそれぞれ1件指定してください。旧オプション `-config`、`-from`、`-to` は廃止しました。

`[logging]` の `path` を指定すると、起動、通知受信、メール送信失敗などのログを標準エラーと指定ファイルの両方に出力します。相対パスは設定ファイルのあるディレクトリを基準にします。既存のファイルには追記し、新規ファイルは所有者だけが読み書きできる権限で作成します。親ディレクトリはあらかじめ作成してください。

`path` を省略すると標準エラーだけに出力します。設定の読み込みに失敗した場合やログファイルを開けない場合は、標準エラーに理由を表示して終了します。

## ビルドと起動

リポジトリ直下から実行します。

```sh
cd listener-go
make main
./main --config "$HOME/.config/chime-detector/config.ini"
```

`Listening on 239.255.42.99:5000` が表示されたら待ち受け中です。SMTP への接続は通知を受信した時点で行います。終了は Ctrl+C です。

| 引数 | 既定値 | 用途 |
| --- | --- | --- |
| `--config` | `config.ini` | リスナー設定ファイル（相対パスは起動ディレクトリ基準） |
| `-group` | `239.255.42.99` | 受信するマルチキャスト IPv4 アドレス |
| `-port` | `5000` | 受信 UDP ポート。メールアカウントファイルの SMTP ポートとは別です |
| `-interface` | `0.0.0.0` | 受信に使う PC 側の IPv4 アドレス。既定では OS が選択します |

## Heartbeat と受信の自動復旧

Pico W は接続時と以後30秒ごとに Heartbeat を送信します。Go 版は通常の Heartbeat をログに残さず、メールも送りません。

- 起動時または最後の Heartbeat から90秒経過すると、途絶を1回記録します。120秒でマルチキャストグループに再参加し、途絶中は以後120秒ごとに再参加します。次の Heartbeat で復旧を記録します。
- 約3秒ごとに受信インターフェースの状態と IPv4 アドレスを確認し、変化があれば再参加します。自動選択時は全インターフェースを確認します。`-interface` でアドレスを固定した場合はそのアドレスが戻るまで待ちます。
- UDP 受信エラー時は1秒後、参加失敗時は3秒後に再試行します。ソケットを作り直してもメール送信待ちと重複判定履歴は維持します。

監視は受信グループ全体で行います。複数台が同じ宛先を使う場合は1台からでも Heartbeat が届けば正常と判断します。旧ファームウェアのチャイムも受信できますが、Heartbeat が届かない環境では定期的に再参加します。

## 通知内容と送信失敗時の動作

受信すると送信元 IP と種類をログに記録します。件名は `Chime detected: chime1` または `Chime detected: chime2` です。本文は種類、送信元 IP、PC での受信日時を含む JSON です。

```json
{"event":"chime1","source_ip":"192.168.1.42","received_at":"2026-12-30T09:15:00+09:00"}
```

通常、Pico W は1件につき同じ通知を1秒間隔で計10回送ります。Go 版は送信元 IP と `timestamp`（Pico W 起動後の経過マイクロ秒）が同じ通知を1件として扱います。送信待ちに登録した直近256件をメモリに記録し、再起動時に消去します。旧形式の `timestamp` がない通知は従来どおり毎回処理します。Go 版は送信元を認証しないため、信頼できる LAN で使用してください。

一時的な通信エラーや SMTP の 4xx 応答では、1 秒後、さらに 2 秒後に再試行します。送信は初回を含めて最大 3 回です。メール本文の送信後に受理されたか分からない場合は、重複を避けるため再送しません。

送信待ちはメモリ上に最大 64 件保持します。満杯のときは新着分のメールを破棄し、ログに記録します。終了時に未送信分は保存されません。
