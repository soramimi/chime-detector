# listener-cpp の開発ガイド

このディレクトリは Linux PC 用の C++17 受信プログラムです。ビルドにはこのディレクトリの Makefile を使います。リポジトリ直下の CMake と Makefile は Pico ファームウェア用です。

## 実装と互換性

- [main.cpp](main.cpp) の `main` が引数と SIGINT を処理し、`receiveEvents` が IPv4 UDP ソケットを準備してマルチキャストグループに参加します。シグナルハンドラは終了フラグの更新だけを行います。
- 送信仕様は [Multicast.cpp](../Multicast.cpp)、受信オプションと標準出力は [tools/listen.py](../tools/listen.py) を参照してください。既定値や形式を変更するときは [README.md](README.md) とヘルプ表示も確認します。
- `printEvent` はデータグラムごとに json-c のパーサーをリセットします。受信バッファは 1024 バイトです。受信長を使って UTF-8 の JSON を解析し、`{"event":"chime1"}` と `{"event":"chime2"}` のみを受理します。余分なフィールド、未知の種類、不正な JSON、NUL を含む入力は無視します。
- 有効な通知ごとに `logEvent` でログを追記し、標準出力には送信元 IPv4 アドレスと種類を空白区切りで出してすぐにフラッシュします。重複抑制は送信側の [NotificationGate.h](../NotificationGate.h) が担当します。
- ログには PC のローカル時刻を使います。追記に失敗しても標準エラーに報告し、端末表示と受信を続けます。

## 変更後の確認

以下は `listener-cpp` で実行します。Makefile は C++ の規格を指定していないため、検証時は明示します。生成物の `listen`、`*.o`、`*.d` はコミット対象から外します。

```sh
make -B CXXFLAGS="-O3 -std=c++17 -Wall -Wextra -Werror"
./listen --help
./listen --port 65536
```

ヘルプは終了コード 0、範囲外のポートは 2 を期待します。[既存の通信テスト](../tests/test_multicast.py)は Python 版を起動するため、C++ 版の受信は以下の手順で確認できます。

### ループバックでの受信確認

このテストでは実際の `/tmp/chime-detector.log` にテスト通知が2行追記されます。既存のログを保持し、追記分を確認してください。

端末1で受信を開始します。

```sh
./listen --group 239.255.42.100 --port 41501 --interface 127.0.0.1
```

端末2で Python 3 の標準ライブラリを使い、ループバック内に限定して送信します。

```sh
python3 - <<'PY'
import socket

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sender:
    sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton("127.0.0.1"))
    sender.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 0)
    for data in (b'{"event":"chime1"}', b'bad', b'{"event":"other"}',
                 b'{"event":"chime1","extra":1}', b'{"event":"chime2"}'):
        sender.sendto(data, ("239.255.42.100", 41501))
PY
```

端末1の起動メッセージに続いて `127.0.0.1 chime1` と `127.0.0.1 chime2` の2行だけが表示され、ログにも [README.md の形式](README.md#ログ) で同じ順に記録されることを確認します。Ctrl+C で正常終了することも確認してください。
