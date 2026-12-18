#pragma once

#include <algorithm>

namespace rx950
{
/**
    Carácter de cada modo de procesamiento.

    Los modos NO mueven los controles del usuario: cambian la "personalidad"
    interna del conversor (filtro anti-aliasing de entrada, error de linealidad
    del DAC, tipo de cuantización, pendiente del filtro de reconstrucción y
    curva de la etapa analógica). Así SAMPLE RATE, BIT DEPTH, etc. siguen
    siendo independientes y predecibles en los tres modos.
*/
struct ModeProfile
{
    const char* name;

    // --- ADC: filtro anti-aliasing previo al sample & hold ---------------
    int    preFilterStages;   // 0 = sin filtro (aliasing completo), 1 = 12 dB/oct, 2 = 24 dB/oct
    double preFilterRatio;    // corte relativo a la frecuencia de muestreo objetivo (0.5 = Nyquist)

    // --- Cuantizador / DAC R-2R --------------------------------------------
    double dnlAmount;         // escala del error de peso de bits (no linealidad diferencial)
    bool   truncate;          // true = truncado (más armónicos), false = redondeo

    // --- Filtro de reconstrucción analógico ---------------------------------
    int    lpfStages;         // 1 = 12 dB/oct, 2 = 24 dB/oct
    double lpfQ1, lpfQ2;

    // --- Etapa de salida analógica ------------------------------------------
    double satMaxDriveDb;     // drive máximo con SATURATION al 100 %
    double satBias;           // asimetría (armónicos pares)
    double emphasisDb;        // pre/de-énfasis: los agudos saturan algo más que los graves
    double lowBodyDb;         // refuerzo de cuerpo en graves tras la etapa
};

enum class Mode : int
{
    clean12 = 0,
    classicS950,
    dirty
};

inline const ModeProfile& getModeProfile (int index) noexcept
{
    static const ModeProfile profiles[3] = {
        // CLEAN 12-BIT: anti-aliasing de 24 dB/oct, DAC casi ideal, filtro Butterworth.
        { "CLEAN 12-BIT", 2, 0.45, 0.35, false, 2, 0.5412, 1.3066,  9.0, 0.06, 1.5, 0.8 },

        // CLASSIC S950: anti-aliasing suave (deja pasar algo de aliasing),
        // DAC con error de bits, filtro de reconstrucción con un ligero realce.
        { "CLASSIC S950", 1, 0.50, 1.00, false, 2, 0.7500, 1.6000, 12.0, 0.12, 3.0, 1.5 },

        // DIRTY: sin anti-aliasing, cuantización truncada, DAC más impreciso,
        // filtro de 12 dB/oct que deja pasar las imágenes del sample & hold.
        { "DIRTY",        0, 0.50, 2.50, true,  1, 0.9000, 0.9000, 20.0, 0.22, 4.5, 2.0 },
    };

    return profiles[std::clamp (index, 0, 2)];
}
} // namespace rx950
