#!/bin/bash
# ChordTap をこのMacに入れます（ダブルクリックで実行）
cd "$(dirname "$0")" || exit 1
VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
mkdir -p "$VST3" "$AU"
rm -rf "$VST3/ChordTap.vst3" "$AU/ChordTap.component"
cp -R ChordTap.vst3 "$VST3/"
cp -R ChordTap.component "$AU/"
xattr -dr com.apple.quarantine "$VST3/ChordTap.vst3" "$AU/ChordTap.component" ChordTap.app 2>/dev/null
killall -9 AudioComponentRegistrar 2>/dev/null
echo ""
echo "ChordTap を入れました。"
echo "  VST3: $VST3/ChordTap.vst3"
echo "  AU  : $AU/ChordTap.component"
echo ""
echo "FL Studio を開き直して、Options > Manage plugins > Find installed plugins を押してください。"
echo "このウィンドウは閉じてかまいません。"
