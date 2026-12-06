# ChordTap（コード進行タップ）

FL Studio などで使える、コード進行プラグイン（Mac: AU / VST3）。
Web版「コード進行タップ」の画面をそのまま使い、タップで和音を変えながら鳴らせます。

- 内蔵音で鳴らす / MIDIを出して好きな音源で鳴らす
- 今の進行をMIDIとしてドラッグ、または保存

## ビルド
GitHub Actions（`.github/workflows/build.yml`）が macOS で自動ビルドし、Releases に `ChordTap-mac.zip` を置きます。

ローカル: `cmake -B build && cmake --build build`

## Web版の画面を更新したとき
`web/chord-player.html` を差し替えて `python3 tools/make_plugin_html.py` を実行すると `Resources/index.html` が作り直されます。
