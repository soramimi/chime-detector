# chime-detector

玄関インターフォンのチャイムに含まれる周波数成分を、Raspberry Pi Pico または Pico 2 で検出するファームウェアです。アナログ音声を ADC で取り込み、約 850 Hz と約 660 Hz の成分の強さをそれぞれ LED で表示します。現在の出力は周波数ごとの検出状態で、チャイムの種類判定と通知は今後の実装範囲です。

![全体像](docs/overview.jpg)

## 入出力

| 用途 | GPIO | 動作 |
| --- | --- | --- |
| アナログ音声入力 | GP28（ADC2） | ADC 入力用にバイアスした音声信号を接続 |
| LED A | GP16 | 850 Hz の推定振幅が 100 ADC カウントを超えると点灯 |
| LED B | GP17 | 660 Hz の推定振幅が 100 ADC カウントを超えると点灯 |

音声回路と Pico の GND を共通にし、入力信号は ADC の入力範囲に収め、基準電圧の半分付近を中心にします。LED は電流制限抵抗を介して接続します。2 つの LED は独立に判定するため、同時に点灯することもあります。

## 信号処理

1. タイマ割り込みで ADC2 を 8 kHz（125 µs 間隔の設定）で読み取ります。1024 サンプルのリングバッファが満杯になると、最古の値を上書きします。
2. メインループは 50 ms の待機後、割り込みを一時停止して、保存済みの値を時系列順にコピーします。このとき、12 ビット ADC の中点である 2048 を引きます。バッファが満杯のとき、解析対象は直近約 128 ms です。
3. 割り込み再開後、対称 Hann 窓をかけ、Goertzel アルゴリズムで 850 Hz と 660 Hz の振幅を推定します。窓の平均係数による振幅低下を補正し、各 LED を更新します。サンプルが 3 件未満の場合は更新を省略します。

実装は [main.cpp](main.cpp) にあります。

## チャイムの録音

どちらも 44.1 kHz、16 ビット PCM、モノラルの WAV です。録音の主音は約 850.4 Hz と 661.3 Hz で、ファームウェアは 850 Hz と 660 Hz を解析します。

| 録音 | 音の並び |
| --- | --- |
| [chime1.wav](chimes/chime1.wav) | 高音と低音が約 150 ms ずつ交互に鳴ります。10 往復を 1 組として 4 組あります。 |
| [chime2.wav](chimes/chime2.wav) | 約 600 ms の高音に続き、低音が約 2.4 秒かけて減衰します。この組が 2 回あります。 |

WAV は検出対象の参考録音です。ファームウェアを試すときは録音を再生し、マイク回路などを通して GP28 に音声を入力します。

## ビルドと書き込み

Pico SDK、CMake、Arm のクロスコンパイラ（`arm-none-eabi-gcc`）が必要です。以下では Pico SDK が `~/pico/pico-sdk` にあるものとします。ボードごとにビルド先を分けています。

```sh
# Raspberry Pi Pico (RP2040)
NAME=blink cmake -S . -B build/pico -DPICO_BOARD=pico -DPICO_SDK_PATH="$HOME/pico/pico-sdk"
cmake --build build/pico

# Raspberry Pi Pico 2 (RP2350)
NAME=blink cmake -S . -B build/pico2 -DPICO_BOARD=pico2 -DPICO_SDK_PATH="$HOME/pico/pico-sdk"
cmake --build build/pico2
```

ボードを BOOTSEL モードで USB 接続し、対象ボードのビルド先に生成された `blink.uf2` を、表示された USB ドライブへコピーします。
