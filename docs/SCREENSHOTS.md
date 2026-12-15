# Native OpenAM-08 editor

The editor renders at 1920 x 1070 (1:1 scale) and resizes freely in the host. These captures come directly from `OpenAm08Shot` running the JUCE editor.

![OpenAM-08 factory default panel](screenshots/preview.png)

![OpenAM-08 illuminated panel with DUAL mode, HOLD, arpeggio, JUNO-106 chorus and touched VCF CUTOFF on the dot-matrix LCD](screenshots/lit.png)

Regenerate the captures from the repository root with `-DOPENAM08_SNAPSHOT=ON`:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DOPENAM08_SNAPSHOT=ON
cmake --build build --config Release --target OpenAm08Shot --parallel
build/OpenAm08Shot_artefacts/Release/OpenAm08Shot docs/screenshots/preview.png 1 0
build/OpenAm08Shot_artefacts/Release/OpenAm08Shot docs/screenshots/lit.png 1 0 lit
```

## OpenVST Manager preview

OpenVST Manager shows `docs/screenshots/preview.png` from `main`, and the GitHub release body and README hero point at the same file.
