#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Motor monofonico do Abissal. Nao depende do JUCE e nao aloca memoria.
// Roda inteiro na taxa sobreamostrada (4x), entao a saturacao quase nao gera aliasing.
namespace sub
{
constexpr float pi = 3.14159265358979f;
constexpr float twoPi = 2.0f * pi;

enum Wave { sine, triangle, square, saw, pulse };
enum Drive { soft, tube, hard, fold };
enum LfoShape { lfoSine, lfoTriangle, lfoSaw, lfoSquare };
enum LfoDest { toFilter, toVolume, toFm };

struct Params
{
    int wave1 = 0, oct1 = 0, wave2 = 3, oct2 = 1;
    float level1 = 1, level2 = 0, detune = 0, fm = 0, clean = 0;
    float pitchAmt = 0, pitchDecay = 0.06f, click = 0, glide = 0.06f;
    int driveType = 0;
    float drive = 0;
    float cutoff = 12000, reso = 0, envAmt = 0, envDecay = 0.3f;
    int lfoShape = 0, lfoDest = 0;
    float lfoDepth = 0;
    float attack = 0.003f, decay = 0.4f, sustain = 1, release = 0.08f;
    float velSens = 0.3f, gain = 1;
    bool legato = true;
};

struct Smooth
{
    float v = 0;
    float next(float target, float k) { return v += (target - v) * k; }
};

class Synth
{
public:
    void prepare(double oversampledRate, int factor)
    {
        sr = (float) oversampledRate;
        controlInterval = factor;
        smoothK = 1.0f - std::exp(-1.0f / (0.005f * sr));
        lfoK = 1.0f - std::exp(-1.0f / (0.002f * sr));
        dcR = 1.0f - twoPi * 3.0f / sr;
        reset();
    }

    void reset()
    {
        numHeld = 0; gate = false; stage = idle;
        env = fenv = penv = clickEnv = 0;
        phase1 = phase2 = lfoPhase = 0;
        s1a = s1b = s2a = s2b = dcX = dcY = clickLp = 0;
        lfoSm = 0; bend = 0; modWheel = 0; counter = 0;
        snap = true;
    }

    void setParams(const Params& np)
    {
        p = np;
        auto k = [this](float seconds) { return 1.0f - std::exp(-1.0f / (std::max(seconds, 0.0005f) * 0.2f * sr)); };
        attackInc = 1.0f / (std::max(p.attack, 0.0005f) * sr);
        decayK = k(p.decay);
        releaseK = k(std::max(p.release, 0.005f));
        fenvK = k(p.envDecay);
        penvK = k(p.pitchDecay);
        clickK = k(0.012f);
        glideK = p.glide < 0.001f ? 1.0f : k(p.glide);
        ratio2 = std::exp2((float) p.oct2 + p.detune / 1200.0f);
        if (snap)
        {
            level1.v = p.level1; level2.v = p.level2; fm.v = p.fm; clean.v = p.clean;
            driveSm.v = p.drive; gain.v = p.gain; cutoffSm.v = std::log2(p.cutoff); lfoDepth.v = p.lfoDepth;
            snap = false;
        }
    }

    // incremento do LFO por amostra sobreamostrada
    void setLfoIncrement(float inc) { lfoInc = inc; }
    void setLfoPhase(float ph) { lfoPhase = ph; lfoLocked = true; }
    void setLfoFree() { lfoLocked = false; }
    void setBend(float semis) { bend = semis; }
    void setModWheel(float v) { modWheel = v; }

    void noteOn(int note, float velocity)
    {
        const bool overlapping = numHeld > 0 && gate;
        remove(note);
        if (numHeld == (int) held.size())
            remove(held[0]);
        held[(size_t) numHeld++] = note;
        targetPitch = (float) note;
        if (! overlapping)
            pitch = targetPitch;           // so desliza entre notas ligadas
        if (overlapping && p.legato)
            return;

        velGain = 1.0f - p.velSens * (1.0f - velocity);
        if (stage == idle)
        {
            // Mesma fase em todo ataque: o grave bate sempre igual.
            phase1 = phase2 = 0;
            s1a = s1b = s2a = s2b = 0;
            velSm = velGain;
        }
        stage = attack;
        gate = true;
        fenv = penv = clickEnv = 1.0f;
        if (! lfoLocked)
            lfoPhase = 0;
    }

    void noteOff(int note)
    {
        remove(note);
        if (numHeld > 0)
            targetPitch = (float) held[(size_t) (numHeld - 1)];
        else if (gate)
            release();
    }

    void allNotesOff() { numHeld = 0; if (gate) release(); }

    float process()
    {
        lfoPhase += lfoInc;
        if (lfoPhase >= 1.0f) lfoPhase -= std::floor(lfoPhase);
        lfoSm += (lfoValue() - lfoSm) * lfoK;

        // Suaviza sempre, mesmo em silencio, para o proximo ataque nao "varrer".
        const float l1 = level1.next(p.level1, smoothK), l2 = level2.next(p.level2, smoothK);
        const float fmA = fm.next(p.fm, smoothK), cl = clean.next(p.clean, smoothK);
        const float dr = driveSm.next(p.drive, smoothK), g = gain.next(p.gain, smoothK);
        const float cut = cutoffSm.next(std::log2(p.cutoff), smoothK);
        const float depth = lfoDepth.next(std::min(1.0f, p.lfoDepth + modWheel), smoothK);

        if (stage == idle)
            return finish(0.0f);

        advanceEnvelopes();
        pitch += (targetPitch - pitch) * glideK;
        velSm += (velGain - velSm) * smoothK;
        const float dip = depth * lfoSm;   // 0 = aberto, 1 = fechado

        if (counter-- <= 0)
        {
            counter = controlInterval - 1;
            const float semis = pitch + bend + penv * p.pitchAmt + 12.0f * (float) p.oct1;
            inc1 = std::min(0.2f, 440.0f * std::exp2((semis - 69.0f) / 12.0f) / sr);
            inc2 = std::min(0.2f, inc1 * ratio2);
            float oct = cut + p.envAmt * fenv;
            if (p.lfoDest == toFilter) oct -= 6.0f * dip;
            const float fc = std::clamp(std::exp2(oct), 20.0f, 18000.0f);
            fg = std::tan(pi * std::min(fc / sr, 0.45f));
            kq = 2.0f - 1.85f * p.reso;
        }

        phase1 += inc1; if (phase1 >= 1.0f) phase1 -= 1.0f;
        phase2 += inc2; if (phase2 >= 1.0f) phase2 -= 1.0f;

        const float index = fmA * fmA * 1.2f * (p.lfoDest == toFm ? 1.0f - dip : 1.0f);
        float ph = phase1 + index * std::sin(twoPi * phase2);
        ph -= std::floor(ph);

        float x = l1 * osc(p.wave1, ph, inc1) + l2 * osc(p.wave2, phase2, inc2);

        // Transiente de ruido filtrado, para o ataque aparecer em caixas pequenas
        seed = seed * 1664525u + 1013904223u;
        const float noise = (float) (int32_t) seed * 4.6566e-10f;
        clickLp += (noise - clickLp) * std::min(1.0f, twoPi * 3500.0f / sr);
        x += clickLp * clickEnv * p.click * 2.5f;

        x = shape(x, dr);
        x = svf(x, s1a, s1b, 1.4f);
        x = svf(x, s2a, s2b, kq);
        x /= 1.0f + 0.6f * p.reso;
        x += cl * std::sin(twoPi * phase1);   // grave limpo, sem saturacao nem filtro

        if (p.lfoDest == toVolume) x *= 1.0f - dip;
        return finish(x * env * velSm * g * 0.7f);
    }

private:
    enum Stage { idle, attack, decay, releasing };

    void release() { gate = false; if (stage != idle) stage = releasing; }

    void remove(int note)
    {
        int w = 0;
        for (int r = 0; r < numHeld; ++r)
            if (held[(size_t) r] != note)
                held[(size_t) w++] = held[(size_t) r];
        numHeld = w;
    }

    void advanceEnvelopes()
    {
        if (stage == attack)
        {
            env += attackInc;
            if (env >= 1.0f) { env = 1.0f; stage = decay; }
        }
        else if (stage == decay)
        {
            env += (p.sustain - env) * decayK;
        }
        else if (stage == releasing)
        {
            env -= env * releaseK;
            if (env < 5.0e-5f) { env = 0; stage = idle; }
        }
        fenv -= fenv * fenvK;
        penv -= penv * penvK;
        clickEnv -= clickEnv * clickK;
        if (fenv < 1e-6f) fenv = 0;
        if (penv < 1e-6f) penv = 0;
        if (clickEnv < 1e-6f) clickEnv = 0;
    }

    float lfoValue() const
    {
        switch (p.lfoShape)
        {
            case lfoTriangle: return 1.0f - std::abs(2.0f * lfoPhase - 1.0f);
            case lfoSaw:      return lfoPhase;                 // abre no tempo e fecha
            case lfoSquare:   return lfoPhase < 0.5f ? 0.0f : 1.0f;
            default:          return 0.5f - 0.5f * std::cos(twoPi * lfoPhase);
        }
    }

    static float blep(float t, float dt)
    {
        if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
        if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
        return 0.0f;
    }

    static float pulseWave(float ph, float dt, float w)
    {
        float other = ph - w; if (other < 0) other += 1.0f;
        return (ph < w ? 1.0f : -1.0f) + blep(ph, dt) - blep(other, dt) - (2.0f * w - 1.0f);
    }

    static float osc(int wave, float ph, float dt)
    {
        switch (wave)
        {
            case triangle: { const float q = ph + 0.25f - std::floor(ph + 0.25f); return 1.0f - 4.0f * std::abs(q - 0.5f); }
            case square:   return 0.75f * pulseWave(ph, dt, 0.5f);
            case saw:      { const float q = ph + 0.5f - std::floor(ph + 0.5f); return 2.0f * q - 1.0f - blep(q, dt); }
            case pulse:    return 0.7f * pulseWave(ph, dt, 0.22f);
            default:       return std::sin(twoPi * ph);
        }
    }

    float shape(float x, float d) const
    {
        if (d < 0.001f) return x;
        const float pre = 1.0f + d * d * 24.0f;
        const float mix = std::min(1.0f, d * 5.0f);
        float y;
        switch (p.driveType)
        {
            case tube: { const float b = 0.45f; y = (std::tanh(pre * x + b) - std::tanh(b)) * 0.95f; break; }
            case hard: y = std::clamp(pre * x, -1.0f, 1.0f) * 0.85f; break;
            case fold: y = std::sin(x * (1.0f + d * 5.0f) * pi * 0.5f); break;
            default:   y = std::tanh(pre * x); break;
        }
        return x + (y - x) * mix;
    }

    float svf(float x, float& a, float& b, float k) const
    {
        const float a1 = 1.0f / (1.0f + fg * (fg + k));
        const float v3 = x - b;
        const float v1 = a1 * a + fg * a1 * v3;
        const float v2 = b + fg * v1;
        a = 2.0f * v1 - a;
        b = 2.0f * v2 - b;
        return v2;
    }

    float finish(float x)
    {
        dcY = x - dcX + dcR * dcY;
        dcX = x;
        if (std::abs(dcY) < 1e-15f) dcY = 0;
        // Protecao de saida: linear ate 0.8, depois arredonda e nunca passa de 1
        const float m = std::abs(dcY);
        if (m <= 0.8f) return dcY;
        return std::copysign(0.8f + 0.19f * std::tanh((m - 0.8f) / 0.19f), dcY);
    }

    Params p;
    std::array<int, 32> held {};
    int numHeld = 0, counter = 0, controlInterval = 4;
    Stage stage = idle;
    bool gate = false, snap = true, lfoLocked = false;
    float sr = 192000, smoothK = 1, lfoK = 1, dcR = 1;
    float env = 0, fenv = 0, penv = 0, clickEnv = 0;
    float attackInc = 1, decayK = 1, releaseK = 1, fenvK = 1, penvK = 1, clickK = 1, glideK = 1;
    float pitch = 36, targetPitch = 36, bend = 0, modWheel = 0, ratio2 = 1, velGain = 1, velSm = 1;
    float phase1 = 0, phase2 = 0, inc1 = 0, inc2 = 0, lfoPhase = 0, lfoInc = 0, lfoSm = 0;
    float fg = 0.1f, kq = 2, s1a = 0, s1b = 0, s2a = 0, s2b = 0, dcX = 0, dcY = 0, clickLp = 0;
    uint32_t seed = 1;
    Smooth level1, level2, fm, clean, driveSm, gain, cutoffSm, lfoDepth;
};
} // namespace sub
