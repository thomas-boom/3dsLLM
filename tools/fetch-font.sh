#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FONT_DIR="$ROOT/romfs/fonts"
mkdir -p "$FONT_DIR"

TTF="$ROOT/resources/JetBrainsMono-Regular.ttf"
BCFNT="$FONT_DIR/JetBrainsMono-Regular.bcfnt"

if [ ! -f "$TTF" ]; then
  echo "Downloading JetBrains Mono..."
  curl -fsSL -L -o "$TTF" \
    "https://github.com/JetBrains/JetBrainsMono/raw/master/fonts/ttf/JetBrainsMono-Regular.ttf"
fi

if ! command -v mkbcfnt >/dev/null 2>&1; then
  echo "mkbcfnt not found. Install devkitPro 3ds-dev tools and ensure mkbcfnt is in PATH."
  echo "Place the generated font at: $BCFNT"
  exit 1
fi

mkbcfnt -o "$BCFNT" "$TTF"
echo "Generated $BCFNT"
