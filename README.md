# chime-detector

玄関インターフォンの2種類のチャイムを Raspberry Pi Pico W / Pico / Pico 2 で識別するファームウェアです。音の高さと継続時間から種類を判定し、呼び出しごとに対応する LED を約2秒間点灯します。Pico W では LED 点灯時に UDP マルチキャストで検出結果を配信できます。

![全体像](docs/overview.jpg)

## Pico W の Wi-Fi 通知

[設定と受信の手順](tools/PICO_W.md) を参照してください。通常は検出直後から1秒間隔で計10回、同じタイムスタンプの通知を送信します。切断中は通知を検出から最大5分間保持し、再接続後に送信を再開します。Pico W は接続時と以後30秒ごとに Heartbeat を送り、Go 版が通信の途絶と復旧を監視します。Go 版は再送をまとめて1通のメールにし、C++ 版と Python 版は受信したパケットごとに表示します。既定の配信先は 239.255.42.99、UDP ポート 5000 です。Wi-Fi の設定はビルド後に手元の PC で行います。

### 用途に応じたリスナーの選び方

Pico W と同じ LAN に接続した PC で、用途に応じて次のどちらかを起動します。

| 用途 | リスナー | 動作 |
| --- | --- | --- |
| PC で受信を確認・記録したい | [C++ 版](listener-cpp/README.md) | マルチキャストを待ち受け、端末に表示してログに記録します。メールは送信しません。 |
| チャイムが鳴ったらメールで知らせてほしい | [Go 版](listener-go/README.md) | マルチキャストを受信し、指定した宛先にメールを送信します。SMTP アカウントが必要です。 |

## 入出力

| 用途 | GPIO | 動作 |
| --- | --- | --- |
| アナログ音声入力 | GP28（ADC2） | ADC 入力用にバイアスした音声信号を接続 |
| LED A | GP16 | chime1（短い交互音）の通知 |
| LED B | GP17 | chime2（長い高音に続く低音）の通知 |

音声回路と Pico の GND を共通にし、入力信号は ADC の入力範囲に収め、基準電圧の半分付近を中心にします。LED は電流制限抵抗を介して接続します。2 つの LED は独立に判定するため、同時に点灯することもあります。

## 信号処理

1. [main.cpp](main.cpp) がタイマ割り込みで ADC2 を 8 kHz で読み取り、1,024 サンプルのリングバッファに保存します。80 サンプル（10 ms）ずつ取り出し、あふれた場合は解析と認識の状態をリセットします。
2. [ToneDetector](ToneDetector.cpp) が直近320サンプル（40 ms）の平均を引き、Hann 窓をかけて Goertzel 法で 850 Hz と 661 Hz の電力を計算します。
3. [ToneFilter](ToneFilter.h) は正規化した窓信号の平均二乗値が 1e-5 以上、純度が開始時 0.40 以上、継続時 0.30 以上の場合に2音を比較します。電力が相手の2倍以上の音を優勢とし、3フレーム連続で確定します。混合音や不明な区間は最大50 msまで許容します。
4. [ChimeDetector](ChimeDetector.h) が2つのステートマシンを並列に更新します。検出後は音の途切れを待ち、同じ発音群での再検出を防ぎます。

| 種類 | 検出条件 |
|---|---|
| [chime1](Chime1Detector.h) | 高音と低音を3往復。各音90〜220 ms、高音の開始間隔240〜360 ms。3回目の低音が90 ms続いた時点で確定 |
| [chime2](Chime2Detector.h) | 高音450〜750 msの後、低音成分が300 ms以上続き、低音優勢を確認すると確定 |

chime2 は専用のフィルタで高音の残響を許容します。高音を確認した後、低音電力が高音電力の0.4倍以上になると低音区間の候補にします。候補の開始から300〜1,300 msの間に、直近3フレームで低音電力が高音電力の1.15倍以上なら検出します。音量と純度の条件は共通です。低音が弱い場合は検出が遅くなります。

[NotificationGate](NotificationGate.h) は同じ種類の前回の検出から10秒未満なら通知を抑制します。抑制中の検出でもタイマーを更新するため、短時間での再押下もまとめられます。コンストラクタ引数で間隔を10 ms単位で変更できます。

## チャイムの録音

どちらも 44.1 kHz、16 ビット PCM、モノラルの WAV です。録音の主音は約 850.4 Hz と 661.3 Hz で、ファームウェアは 850 Hz と 661 Hz を解析します。

| 録音 | 音の並び |
| --- | --- |
| [chime1.wav](chimes/chime1.wav) | 高音と低音が約 150 ms ずつ交互に鳴ります。10 往復を 1 組として 4 組あります。 |
| [chime2.wav](chimes/chime2.wav) | 約 600 ms の高音に続き、低音が約 2.4 秒かけて減衰します。この組が 2 回あります。 |

WAV は検出対象の参考録音です。ファームウェアを試すときは録音を再生し、マイク回路などを通して GP28 に音声を入力します。

## PC でのテスト

C++17 コンパイラと Python 3（NumPy、SciPy）が必要です。リポジトリ直下で実行します。

```sh
./tests/run.sh
```

ステートマシンの境界条件をテストし、同梱 WAV を 8 kHz、12ビット ADC 相当に変換してファームウェアと同じ検出器に入力します。出力の各行には検出時刻（ms）、種類（1、2）、通知（0 は抑制）を組にして表示します。chime1 は4群、chime2 は2群、各録音で通知1回を期待します。chime2 の低音の減衰量は参考値として表示し、判定には使いません。

音量、雑音、再生速度を変えた録音と合成音も検証します。閾値は暫定値です。実際のマイクでの誤検出率や、各ボードで処理が10 ms以内に完了するかは実機で確認してください。

## ビルドと書き込み

Pico SDK、CMake、Arm のクロスコンパイラ（`arm-none-eabi-gcc`）が必要です。以下では Pico SDK が `~/pico/pico-sdk` にあるものとします。ボードごとにビルド先を分けています。

```sh
# Raspberry Pi Pico W (RP2040)
export PICO_SDK_PATH="$HOME/pico/pico-sdk"
git -C "$PICO_SDK_PATH" submodule update --init lib/cyw43-driver lib/lwip
make pico_w
python3 tests/test_multicast.py
python3 tools/configure.py build/pico_w/blink.uf2
# 書き込み後、同じ LAN の PC で実行
python3 tools/listen.py
```

Pico W では設定済みの `chime-private.uf2` を BOOTSEL モードでコピーします。以下は Wi-Fi を使わない機種向けです。

```sh
# Raspberry Pi Pico (RP2040)
NAME=blink cmake -S . -B build/pico -DPICO_BOARD=pico -DPICO_SDK_PATH="$HOME/pico/pico-sdk"
cmake --build build/pico

# Raspberry Pi Pico 2 (RP2350)
NAME=blink cmake -S . -B build/pico2 -DPICO_BOARD=pico2 -DPICO_SDK_PATH="$HOME/pico/pico-sdk"
cmake --build build/pico2
```

ボードを BOOTSEL モードで USB 接続し、対象ボードのビルド先に生成された `blink.uf2` を、表示された USB ドライブへコピーします。
