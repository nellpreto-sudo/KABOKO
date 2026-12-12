# KABOKO

Plugin VST3 de mixbus (glue + harmónicos + limiter) em JUCE 8 / C++17, para Windows x64.
Design original: uma cadeia equivalente em função, sem engenharia reversa de nenhum plugin comercial.
Os valores são decisões de design, a calibrar por ouvido e por medição.

## Cadeia de sinal

```
IN -> Input gain (±12 dB) + Peak/RMS
   -> Tilt fixo (bell +1.5a dB @650 Hz Q0.5, -0.8a dB @6 kHz, high shelf +1.0a dB @12 kHz)
   -> Core / Amount: saturação paralela (<100 Hz e >10 kHz, LR4), tanh assimétrico, OS 1x/2x/4x
   -> Widener M/S (lado > 400 Hz x (1 + 0.25a); lado < 400 Hz para mono)
   -> Multibanda 3 bandas (LR4 @200 Hz e @2.5 kHz), SC INT/EXT, zona alvo de GR 1.5..3 dB
   -> Tone EQ pós-harmónicos (low shelf 150 Hz, bell 650 Hz, high shelf 10 kHz, ±6 dB)
   -> Limiter look-ahead 1.5 ms (Drive 0..12 dB, release 10..250 ms conforme o fator de crista, deteção de pico intersample)
   -> Auto-gain (RMS in/out) + Output gain (±12 dB) + Peak/RMS
```

`a` = Amount / 100 (0 a 2).

## Controlos

- Knobs: arrastar na vertical (Shift para ajuste fino), duplo clique repõe o padrão.
- Amount 0-200 % e modo CLEAN / BALANCED / BOLD (clicar no texto por baixo do knob).
- Header: presets (< >), OS 1x/2x/4x, A/B, ACTIVE (bypass).
- Multiband (rodapé): MULTIBAND on/off, SC INT/EXT (side-chain externo no bus 2 do plugin).
- Medidores: Input e Output com zona alvo verde (RMS -18..-14 / Peak -9..-5 no input), GR por banda e GR do limiter.

## Compilar

O workflow `.github/workflows/windows-build.yml` compila o VST3 no GitHub Actions (aba Actions, artefacto `KABOKO-Windows-x64-VST3`).

Local (Windows, Visual Studio 2022 + CMake):

```
cmake -S . -B build -A x64
cmake --build build --config Release --target KABOKO_VST3
```

O bundle fica em `build/KABOKO_artefacts/Release/VST3/KABOKO.vst3`. Copia para `C:\Program Files\Common Files\VST3`.

## Notas

- Latência reportada ao host: look-ahead do limiter + latência do oversampling.
- THD, tempos e valores do tilt são alvos iniciais, ainda não medidos.
