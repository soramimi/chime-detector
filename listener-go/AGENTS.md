# listener-go の開発ガイド

このディレクトリは Pico W の通知を受信し、メールを送信する Go モジュールです。受信とログ記録だけを行う [C++ 版](../listener-cpp/README.md)とは独立してビルドします。

## 実装と互換性

- [main.go](main.go) の `main` が引数と SMTP 設定を読み、`listen` が IPv4 マルチキャストに参加します。引数や設定を変更するときは `-h` と [README.md](README.md) の記載を合わせます。
- 送信形式は [Multicast.cpp](../Multicast.cpp) を参照してください。`receive` は 1024 バイト以内の UTF-8 JSON で、`event` だけを持ち、値が `chime1` または `chime2` の通知を受理します。重複抑制は [NotificationGate.h](../NotificationGate.h) が担当します。
- 受信時に送信元 IP と時刻を確定し、容量 64 のチャネルに入れます。メール送信中も UDP 受信を続けられるよう、満杯時はログを残して新着分を破棄します。
- [notification.go](notification.go) の `runWorker` が順番に処理します。再試行時は同じ Message-ID と本文を使います。SMTP DATA の最終応答が不明な場合や受理後の QUIT 失敗では再送しません。
- `mailaccount.ini` は Git の追跡対象です。実際の認証情報はリポジトリ外に置き、テストやログ、ドキュメントに含めないでください。

## 変更後の確認

`listener-go` で実行します。Makefile の既定ターゲットは空なので、ビルドには `main` を明示します。

```sh
go test ./...
go vet ./...
make main
./main -h
```

[main_test.go](main_test.go) ではループバックでの受信とメール本文を、[notification_test.go](notification_test.go) では再試行と送信待ち中の受信を確認します。送信処理のテストには `runWorker` の送信関数と待機関数を差し替えて使えます。実際の SMTP アカウントは不要です。
