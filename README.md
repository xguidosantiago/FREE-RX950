# RX950 — Classic AD/DA Converter

Plugin de audio (VST3 / AU / Standalone) en C++ con JUCE 8. Recrea el carácter de conversión AD/DA de los samplers de 12 bits de finales de los 80: calidez, pegada, textura digital y un aliasing controlado. No es un simple bitcrusher.

## Compilar

Necesitas CMake 3.22 o superior y un compilador C++17. JUCE 8.0.4 se descarga solo, o puedes usar una copia local con `-DJUCE_DIR=/ruta/a/JUCE`.

**macOS (VST3 + AU + Standalone)**

```bash
cmake -B build -G Xcode
cmake --build build --config Release
# Resultados en build/RX950_artefacts/Release/{VST3,AU,Standalone}
```

Copia `RX950.vst3` a `~/Library/Audio/Plug-Ins/VST3` y `RX950.component` a `~/Library/Audio/Plug-Ins/Components`. Para validar el AU: `auval -v aufx Rx95 Rxau`.

**Windows (VST3 + Standalone)**

```bat
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

**Tests offline del DSP**

```bash
cmake -B build -DRX950_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target RX950Tests
./build/RX950Tests_artefacts/Release/RX950Tests ./out   # también guarda una captura de la interfaz
```

Antes de distribuirlo, recomiendo pasarlo por [pluginval](https://github.com/Tracktion/pluginval) con nivel de rigurosidad 10.

> Antes de publicarlo, cambia `COMPANY_NAME`, `BUNDLE_ID`, `PLUGIN_MANUFACTURER_CODE` y `PLUGIN_CODE` en `CMakeLists.txt`. Son valores provisionales. Por la misma razón, el plugin no usa marcas ni logotipos de terceros.

## Flujo de señal

```
IN ─┬─ INPUT GAIN ─ [CONVERSOR: SAMPLE RATE + BIT DEPTH] ─ [LOW-PASS] ─ [SATURATION ⟲ sobremuestreo] ─ DC ─ AUTO GAIN ─┐
    │                                                                                                               MIX ─ OUTPUT GAIN ─ OUT
    └──────────────────────────── dry retrasado exactamente la latencia del camino wet ───────────────────────────┘
```

Cada etapa es una clase independiente en `Source/dsp/`, y `Engine` las encadena. El motor no depende del `AudioProcessor`, así que se puede probar y modificar por separado.

| Archivo | Etapa |
|---|---|
| `ConverterStage.h` | Reducción de frecuencia de muestreo y de bits (ADC + DAC) |
| `AnalogFilterStage.h` | Filtro de reconstrucción pasa-bajos |
| `AnalogOutputStage.h` | Saturación analógica con sobremuestreo |
| `ModeProfile.h` | Carácter de cada modo (todas las constantes de "sonido" en un solo sitio) |
| `Engine.h/.cpp` | Cadena completa, suavizado, mezcla, auto gain, clip |

## Cómo está modelado

**Sample rate (ADC + sample & hold).** Primero un filtro anti-aliasing que sigue a la frecuencia elegida, con una pendiente que depende del modo. Después un sample & hold con reloj fraccionario: el instante de muestreo no queda atado a la rejilla del host y la señal se interpola en ese instante. Cada escalón de la retención de orden cero se suaviza con un polyBLEP de 2 puntos. Así se conservan el aliasing y las imágenes propias del conversor, sin el ruido de "jitter" que aparece cuando la relación entre frecuencias no es entera (por ejemplo, 26,04 kHz sobre 44,1 kHz).

**Bit depth (cuantizador + DAC R‑2R).** Cuantización lineal sin dither, como un ADC de 12 bits, con saturación dura a fondo de escala. La resolución es continua (por ejemplo, 11,5 bits). El DAC se modela como una escalera R‑2R con pequeños errores fijos en el peso de cada bit (no linealidad diferencial). Esos errores producen la distorsión de cruce de bajo nivel típica de los DAC antiguos. DIRTY trunca en lugar de redondear.

**Filtro analógico.** Dos SVF TPT en cascada, estables aunque el corte se module rápido. Ganancia unitaria en graves.

**Etapa de salida.** Pre-énfasis de agudos, luego una no linealidad `tanh` asimétrica (armónicos pares e impares) y después el de-énfasis inverso. Además hay un refuerzo sutil de cuerpo a 90 Hz. La curva está normalizada a ganancia unitaria en pequeña señal, así que con ajustes moderados solo redondea los picos. El sobremuestreo es IIR polifásico (OFF / 2x / 4x).

## Modos

Los modos cambian el carácter interno, no la posición de los controles. SAMPLE RATE y BIT DEPTH siguen siendo independientes en los tres.

| | CLEAN 12-BIT | CLASSIC S950 | DIRTY |
|---|---|---|---|
| Anti-aliasing de entrada | 24 dB/oct | 12 dB/oct (deja pasar algo) | ninguno |
| Error del DAC | bajo | medio | alto |
| Cuantización | redondeo | redondeo | truncado |
| Filtro de reconstrucción | 24 dB/oct, plano | 24 dB/oct con ligero realce | 12 dB/oct (deja imágenes) |
| Drive máximo de saturación | 9 dB | 12 dB | 20 dB |

## Latencia

- El conversor usa 1 muestra fija (necesaria para el polyBLEP).
- El sobremuestreo añade 4 muestras con 2x y 6 con 4x (a 44,1/48 kHz).
- Con **OVERSAMPLING = OFF**, la latencia total es de 1 muestra.
- La latencia se reporta al host y el camino dry se compensa de forma exacta, así que MIX nunca produce filtrado en peine.
- Activar o desactivar etapas no cambia la latencia. Solo la cambia el factor de sobremuestreo.

## Resultados de los tests (Linux, Release)

- Ruido de cuantización a 12 bits: −74 dBFS RMS. El teórico es −77; la diferencia es el error del DAC.
- Alias de un tono de 7 kHz muestreado a 10 kHz: −19,5 dB en CLEAN, −9,7 dB en CLASSIC y −2,2 dB en DIRTY.
- Saturación al 35 % (CLASSIC) con un seno de 100 Hz a −6 dBFS: H2 −39 dB, H3 −30 dB y 0,7 dB de compresión de picos. A −30 dBFS, la ganancia es prácticamente unitaria.
- Alineación dry/wet con sobremuestreo: residuo por debajo de −110 dB.
- Estrés con automatización aleatoria, bloques de 1 a 2048 muestras y frecuencias de 44,1/48/96 kHz: sin NaN ni Inf.
- CPU: unas 64 veces tiempo real en estéreo con 4x y todas las etapas activas (alrededor del 1,6 % de un núcleo).

## Ajustar el sonido

Todas las constantes de carácter están en `Source/dsp/ModeProfile.h`: pendientes, Q, error del DAC, drive, asimetría, énfasis y cuerpo. Los valores actuales se han elegido para que suenen bien, no a partir de mediciones de un equipo real. Si tienes acceso a un sampler original, lo ideal es grabar barridos y ajustar estas constantes comparando de oído y con analizador.
