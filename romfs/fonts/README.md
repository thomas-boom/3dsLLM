# Fonts

This app expects `JetBrainsMono-Regular.bcfnt` in this directory at build/runtime.

Generate it after installing devkitPro tools:

```bash
make font
# or
./tools/fetch-font.sh
```

The script downloads `resources/JetBrainsMono-Regular.ttf` (SIL OFL 1.1, JetBrains Mono)
and converts it with `mkbcfnt`.

If `mkbcfnt` is unavailable, build a BCFNT from the TTF on a machine with devkitPro
installed and place it here as `JetBrainsMono-Regular.bcfnt`.
