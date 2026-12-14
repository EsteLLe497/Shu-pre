#include <istream>
#include <ostream>
#include "title/TitleLipSync.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace
{
    constexpr int order = 12;
    constexpr float pi = 3.14159265359f;

    // LPCの包絡で最初の二つの共鳴を探す。音声や話者によってずれるため、手動補正も保持する。
    int estimateVowel(const std::vector<float>& signal, int center, int rate, const std::vector<float>& window,
        const std::vector<std::array<float, order + 1>>& spectrum)
    {
        const int count = static_cast<int>(window.size());
        const int first = center - count / 2;
        const auto at = [&](int index)
        {
            return index >= 0 && index < static_cast<int>(signal.size()) ? signal[index] : 0.0f;
        };
        float periodicity = 0;
        for (int lag = rate / 420; lag <= rate / 85; ++lag)
        {
            float current = 0, delayed = 0, cross = 0;
            for (int n = lag; n < count; ++n)
            {
                const float a = at(first + n), b = at(first + n - lag);
                current += a * a;
                delayed += b * b;
                cross += a * b;
            }
            if (current > 0 && delayed > 0) periodicity = std::max(periodicity, cross / std::sqrt(current * delayed));
        }
        if (periodicity < 0.58f) return TitleLipSync::closed;

        std::array<float, order + 1> correlations{};
        for (int lag = 0; lag <= order; ++lag)
            for (int n = lag; n < count; ++n)
            {
                const float a = at(first + n) - 0.95f * at(first + n - 1);
                const float b = at(first + n - lag) - 0.95f * at(first + n - lag - 1);
                correlations[lag] += a * b * window[n] * window[n - lag];
            }

        std::array<float, order + 1> coeffs{ 1.0f };
        float error = correlations[0];
        for (int n = 1; n <= order && error > 1e-8f; ++n)
        {
            float sum = correlations[n];
            for (int i = 1; i < n; ++i) sum += coeffs[i] * correlations[n - i];
            const float reflection = std::clamp(-sum / error, -0.98f, 0.98f);
            const auto previous = coeffs;
            coeffs[n] = reflection;
            for (int i = 1; i < n; ++i) coeffs[i] += reflection * previous[n - i];
            error *= 1.0f - reflection * reflection;
        }
        std::array<float, order + 1> coefficientProducts{};
        for (int lag = 0; lag <= order; ++lag)
            for (int n = lag; n <= order; ++n)
                coefficientProducts[lag] += coeffs[n] * coeffs[n - lag];
        float f1 = 0, f2 = 0;
        float previous = std::numeric_limits<float>::max(), before = previous;
        for (size_t bin = 0; bin < spectrum.size(); ++bin)
        {
            const auto& cosines = spectrum[bin];
            float power = 0;
            for (int lag = 0; lag <= order; ++lag) power += coefficientProducts[lag] * cosines[lag];
            const float hz = 180.0f + 25.0f * (static_cast<float>(bin) - 1.0f);
            if (bin > 1 && previous < before && previous < power)
            {
                if (f1 == 0 && hz <= 1100) f1 = hz;
                else if (f1 > 0 && hz > f1 + 180) { f2 = hz; break; }
            }
            before = previous;
            previous = power;
        }
        if (!f2) return TitleLipSync::closed;
        constexpr float centers[][2] = { { 760, 1440 }, { 310, 2340 }, { 365, 1400 }, { 510, 2010 }, { 485, 930 } };
        float best = std::numeric_limits<float>::max();
        int result = TitleLipSync::closed;
        for (int n = 0; n < 5; ++n)
        {
            const float d1 = (f1 - centers[n][0]) / 195, d2 = (f2 - centers[n][1]) / 430;
            const float distance = d1 * d1 + d2 * d2;
            if (distance < best) { best = distance; result = n + 1; }
        }
        return result;
    }
}

void TitleLipSync::analyze(const std::vector<unsigned char>& pcm, unsigned int rate)
{
    *this = {};
    if (rate < 8000 || pcm.size() < sizeof(std::int16_t)) return;
    const size_t samples = pcm.size() / sizeof(std::int16_t);
    duration = static_cast<float>(samples) / rate;
    const unsigned int stride = std::max(1u, rate / 10000);
    const int lowRate = rate / stride;
    std::vector<float> signal(samples / stride);
    for (size_t n = 0; n < signal.size(); ++n)
    {
        for (unsigned int i = 0; i < stride; ++i)
        {
            std::int16_t value;
            std::memcpy(&value, pcm.data() + (n * stride + i) * sizeof(value), sizeof(value));
            signal[n] += static_cast<float>(value);
        }
        signal[n] /= 32768.0f * stride;
    }
    std::vector<float> window(static_cast<size_t>(lowRate * 0.032f));
    for (size_t n = 0; n < window.size(); ++n)
        window[n] = 0.54f - 0.46f * std::cos(2 * pi * n / (window.size() - 1));
    std::vector<std::array<float, order + 1>> spectrum(128);
    for (size_t bin = 0; bin < spectrum.size(); ++bin)
        for (int lag = 0; lag <= order; ++lag)
            spectrum[bin][lag] = (lag ? 2.0f : 1.0f) * std::cos(2 * pi * (180.0f + 25.0f * bin) * lag / lowRate);

    const size_t frames = static_cast<size_t>(std::ceil(duration * framesPerSecond));
    shapes.assign(frames, closed);
    levels.assign(frames, 0);
    overrides.assign(frames, automatic);
    for (size_t frame = 0; frame < frames; ++frame)
    {
        const size_t first = std::min(frame * lowRate / 100, signal.size());
        const size_t last = std::min((frame + 1) * lowRate / 100, signal.size());
        if (first == last) continue;
        float energy = 0;
        for (size_t n = first; n < last; ++n) energy += signal[n] * signal[n];
        const float rms = std::sqrt(energy / (last - first));
        levels[frame] = std::clamp((rms - 0.006f) * 9.0f, 0.0f, 1.0f);
        if (levels[frame] > 0)
            shapes[frame] = estimateVowel(signal, static_cast<int>((first + last) / 2), lowRate, window, spectrum);
    }
    const auto raw = shapes;
    for (size_t n = 1; n + 1 < raw.size(); ++n)
        if (raw[n - 1] == raw[n + 1]) shapes[n] = raw[n - 1];
}

TitleMouthPose TitleLipSync::sample(float seconds, float strength) const
{
    TitleMouthPose pose{};
    if (!(seconds >= 0 && seconds < duration)) return pose;
    const float position = std::max(0.0f, seconds * framesPerSecond - 0.5f);
    const size_t first = std::min(static_cast<size_t>(position), shapes.size() - 1);
    const float blend = position - std::floor(position);
    for (size_t n = 0; n < 2; ++n)
    {
        const size_t frame = first + n;
        if (frame >= shapes.size()) break;
        const bool manual = overrides[frame] != automatic;
        const int shape = manual ? overrides[frame] : shapes[frame];
        if (shape > closed)
            pose[shape - 1] += (n ? blend : 1 - blend) * std::clamp((manual ? 0.85f : levels[frame]) * strength, 0.0f, 1.0f);
    }
    return pose;
}

// 解析済みの母音も保存し、固定会話では原音からの再解析を省く。
void TitleLipSync::writeFrames(std::ostream& output) const
{
    for (size_t i = 0; i < levels.size(); ++i)
        output << levels[i] << ' ' << shapes[i] << ' ' << overrides[i] << '\n';
}

bool TitleLipSync::readFrames(std::istream& input, float seconds)
{
    if (!(seconds > 0 && seconds <= 180)) return false;
    const size_t count = static_cast<size_t>(std::ceil(seconds * framesPerSecond));
    TitleLipSync next;
    next.duration = seconds;
    next.levels.resize(count);
    next.shapes.resize(count);
    next.overrides.resize(count);
    for (size_t i = 0; i < count; ++i)
    {
        if (!(input >> next.levels[i] >> next.shapes[i] >> next.overrides[i])
            || !(next.levels[i] >= 0 && next.levels[i] <= 1)
            || next.shapes[i] < closed || next.shapes[i] > o
            || next.overrides[i] < automatic || next.overrides[i] > o) return false;
    }
    if (!(input >> std::ws).eof()) return false;
    *this = std::move(next);
    return true;
}
