# ePC-8801MA との機能対応表

ePC-8801MA（Common Source Project）の機能を基準に、BubiC-8801MA の対応状況をまとめる。
エミュレーションコアはほぼそのまま引き継いでおり、未対応の多くは「コアにはあるが UI がない」か「ホスト側（録音・録画・プリンタ）が未実装」のどちらか。
基準はオリジナルのメニュー定義 `src/res/pc8801ma.rc`。Windows 固有の項目（Direct2D / Direct3D9 / DirectInput / DWM）は対象外とした。

凡例: ○ 対応 / △ 一部対応 / × 未対応

## Control

| 機能 | 対応 | 備考 |
|---|---|---|
| リセット | ○ | |
| CPU 速度倍率（x1〜x16） | ○ | x0.25 / x0.5 も追加 |
| Full Speed | ○ | 「リミッター解除」 |
| Drive VM in M1/R/W Cycle | × | UI なし（常にオン） |
| 貼り付け / 貼り付け停止（Auto Key） | ○ | 全角英数・かなは半角に変換して入力。漢字など打てない文字は捨てる |
| ローマ字かな変換 | ○ | |
| ステートセーブ / ロード（10 スロット） | ○ | サムネイル付きのダイアログ |
| デバッガ（メイン CPU / サブ CPU） | ○ | |

## FD・CMT・CD-ROM

| 機能 | 対応 | 備考 |
|---|---|---|
| 5インチ FD（FD1 / FD2）の挿入・取り出し・最近使ったファイル | ○ | D88 マルチイメージ対応 |
| 空ディスクの作成（2D / 2HD） | ○ | |
| 書き込み禁止 / Correct Timing / CRC エラー無視 | ○ | |
| 8インチ FD（FD3 / FD4、空の 8inch-2D 作成を含む） | × | コアにあるが UI なし |
| CMT の再生・録音・取り出し・最近使ったファイル | ○ | 再生 .cas / .cmt / .t88、.n80 の直接読み込み、録音 .cas / .cmt |
| CD-ROM の挿入・取り出し・最近使ったファイル | ○ | .cue / .ccd。`CDBIOS.ROM` が必要 |

## Device

| 機能 | 対応 | 備考 |
|---|---|---|
| 起動モード（N88-V1(S) / V1(H) / V2 / N） | ○ | |
| N88-V2(CD) mode | ○ | 起動モードではなく、起動デバイス「CD-ROM」または「自動」で選ぶ |
| CPU（Z80 8MHz / 4MHz / 8MHz FE2/MC） | ○ | |
| DIP Switch: Memory Wait | × | UI なし（常にオフ） |
| Drive: 8inch FD / CD-ROM の接続 | × | UI なし（5インチ FD と CD-ROM が常に接続） |
| Joystick: ジョイスティック | × | ホストのゲームパッドはジョイスティックポートに入らず、固定のキー割り当てになる |
| Joystick: バスマウス | ○ | |
| Sound: 音源構成（OPNA / OPN / OPN+OPNA / OPN+OPN / OPNA+OPNA / OPNA+OPN） | △ | SOUND BOARD II（OPNA）の ON/OFF のみ。2枚構成は選べない |
| Sound: HMB-20 / GSX-8800 / PCG-8100 | × | コアにあるが UI なし（常にオフ） |
| Sound: CMD SING | × | UI なし（常にオン） |
| Sound: Play FDD Noise | × | コアにあるが UI なし（常にオフ） |
| Display: 高解像度 / 標準 | ○ | |
| Display: スキャンライン自動 / スキャンライン | ○ | |
| Display: VBLANK 外のパレット変更を無視 | ○ | |
| Printer: ファイル出力 / JAST SOUND | × | ホスト側が未実装、UI なし |
| Special Features: M88 DiskDrv | × | コアにあるが UI なし |
| Special Features: QUASI88 擬似 CMT | ○ | |

## Host

| 機能 | 対応 | 備考 |
|---|---|---|
| 動画録画（60 / 30 / 15fps） | ○ | 要 ffmpeg。MP4（H.264 + AAC）。録画中は早送り不可。Windows / Linux は未確認 |
| WAV 録音 | ○ | |
| スクリーンショット | ○ | |
| ウィンドウ倍率・フルスクリーン | ○ | x1.0〜x3.0 |
| ストレッチ方式の選択（ウィンドウ / フルスクリーン） | × | |
| 画面の回転 | × | |
| RGB フィルタ | ○ | 「ホスト > 画面 > 画面フィルタ」。最大 x3 で掛け、残りの拡大は GPU |
| サンプリング周波数・レイテンシ | ○ | |
| Realtime Mix / Light Weight Mix | ○ | 「ホスト > サウンド」 |
| 音量（デバイス別） | △ | マスター音量と FM / SSG / ADPCM / リズムのミュートのみ |
| ジョイスティック #1 / #2 の設定 | × | |
| Joystick To Keyboard | △ | 割り当ては固定（十字キー・スティック・ボタン 1〜4） |
| ステータスバー | ○ | 表示・非表示の切り替えはなし |

## BubiC-8801MA だけの機能

| 機能 | 備考 |
|---|---|
| 起動デバイスの選択（自動 / ROM / FD / CD-ROM） | 「自動」は CD → FD1 → ROM の順 |
| マウス擬似ジョイスティック | |
| 拡張RAMの容量（なし / 128KB / 256KB / 512KB） | 「デバイス > 拡張RAM」。既定は 128KB（ePC-8801MA と同じ）。変更するとリセットする |
| レジューム（前回の状態から再開） | 「ホスト > システム」で ON/OFF（既定 OFF）。ON の間は終了時に `pc8801ma.resume.sta` へ保存し、起動時に復元する。終了後に書き換えられたディスクイメージはファイルから入れ直す |
| US / JIS キー配列の切り替え | |
| 画面フィルタのニアレストネイバー / バイリニア / ピクセルアート | SDL3 のテクスチャスケールモード。RGB フィルタと同じメニューで択一 |
| 多言語 UI | 8 言語 |
| ウィンドウ位置の記憶 | |
| macOS / Linux / Windows 対応 | SDL3 + Dear ImGui |
