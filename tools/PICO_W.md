# Pico W のマルチキャスト通知

## 書き込みと受信

1. PC で ZIP を展開し、blink.uf2、configure.py、listen.py があるフォルダでターミナルを開きます。Python 3 の標準ライブラリだけを使います。Windows では python3 を py に読み替えてください。
2. `python3 configure.py` を実行し、2.4 GHz の WPA2-Personal（AES）ネットワークの SSID とパスワードを手元の端末で入力します。SSID は UTF-8 で1〜32バイト、パスワードは8〜63バイトです。
3. BOOTSEL を押しながら Pico W を USB 接続し、RPI-RP2 に **chime-private.uf2** をコピーします。基板上の LED は Wi-Fi 接続と DHCP による IP アドレス取得後に点灯します。
4. 同じ LAN の PC で `python3 listen.py` を実行してからチャイムを鳴らします。送信元 IP アドレスと chime1 または chime2 が表示されます。終了は Ctrl+C です。

**chime-private.uf2 と書き込み後の本体にはパスワードが平文で含まれます。** 共有や Git への登録を避けてください。設定を変更するときは元の blink.uf2 を使い、既存ファイルを上書きしないよう `--output new-private.uf2` で別名を指定します。未設定の blink.uf2 では外付け LED と音声検出だけが動作します。

## 通信仕様

- IPv4 UDP マルチキャスト、宛先 239.255.42.99、ポート 5000、TTL 1。
- 外付け LED の点灯開始と同時に、GP16 なら `{"event":"chime1"}`、GP17 なら `{"event":"chime2"}` を1データグラム送ります。UTF-8 で改行と末尾の NUL は含みません。録音データは送りません。
- 同じ種類の前回の検出から10秒未満の繰り返しは通知しません。Wi-Fi 切断時は自動再接続し、オフライン中の通知は破棄します。UDP の到達保証、再送、認証、暗号化はありません。信頼できる LAN で使ってください。
- 宛先変更は configure.py と listen.py の両方で同じ `--group 239.255.42.100 --port 5001` などを指定します。239.0.0.0/8 の範囲が使えます。

## 受信できない場合

基板上の LED が点灯しない場合は SSID、パスワード、2.4 GHz、WPA2、DHCP を確認します。点灯する場合は PC の受信ファイアウォール、アクセスポイントの端末間通信の制限やマルチキャスト設定を確認してください。PC に複数のネットワークがある場合は `python3 listen.py --interface 192.168.1.20` のように PC 自身の LAN 側 IPv4 アドレスを指定します。
