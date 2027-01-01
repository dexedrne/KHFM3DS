#!/bin/bash
set -eu
name=KHSMC
setdir="$name/Assets.xcassets/AppIcon.appiconset"
mkdir -p "$setdir" "$name/icons"
echo '{"info":{"author":"xcode","version":1}}' > "$name/Assets.xcassets/Contents.json"
echo '{"images":[{"idiom":"universal","platform":"ios","size":"1024x1024","filename":"Icon.png"}],"info":{"author":"xcode","version":1}}' > "$setdir/Contents.json"
sips -s format png -z 1024 1024 "$(dirname "$0")/Beach.jpg" --out "$setdir/Icon.png"
xcrun actool "$name/Assets.xcassets" --compile "$name/icons" --platform iphoneos --target-device iphone --minimum-deployment-target 18.0 --app-icon AppIcon --output-partial-info-plist "$name/icon.plist"
