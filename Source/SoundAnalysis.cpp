#include "SoundAnalysis.h"
#include <juce_dsp/juce_dsp.h>

using namespace juce;

namespace SoundAnalysis
{
    namespace
    {
        constexpr double rate = 44100.0;
        constexpr int order = 11, size = 1 << order, hop = 512, bins = size / 2 + 1, numBands = 40, numCepstra = 14;
        // 13 Mittel + 14 Streuungen (Klangfarbe), Helligkeit, Rauschen, drei Zeiten = 32
        static_assert (numCepstra - 1 + numCepstra + 2 + 3 == numFeatures);

        struct Tables
        {
            std::vector<float> window, bands, cosine;       // bands: numBands x bins, cosine: numCepstra x numBands
            Tables() : window ((size_t) size), bands ((size_t) (numBands * bins)), cosine ((size_t) (numCepstra * numBands))
            {
                for (int i = 0; i < size; ++i)
                    window[(size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) (size - 1));
                const auto mel = [] (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); };
                const auto hz = [] (double m) { return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); };
                std::array<double, numBands + 2> edge {};
                for (int i = 0; i < numBands + 2; ++i)
                    edge[(size_t) i] = hz (mel (30.0) + (mel (18000.0) - mel (30.0)) * i / (numBands + 1));
                for (int b = 0; b < numBands; ++b)
                    for (int k = 0; k < bins; ++k)
                    {
                        const double f = k * rate / size, lo = edge[(size_t) b], mid = edge[(size_t) b + 1], hi = edge[(size_t) b + 2];
                        bands[(size_t) (b * bins + k)] = (float) jmax (0.0, jmin ((f - lo) / (mid - lo), (hi - f) / (hi - mid)));
                    }
                for (int c = 0; c < numCepstra; ++c)
                    for (int b = 0; b < numBands; ++b)
                        cosine[(size_t) (c * numBands + b)] = std::sqrt ((c == 0 ? 1.0f : 2.0f) / (float) numBands)
                                                            * std::cos (MathConstants<float>::pi * (float) c * ((float) b + 0.5f) / (float) numBands);
            }
        };

        float distance2 (const Features& a, const Features& b)
        {
            float d = 0.0f;
            for (int i = 0; i < numFeatures; ++i) d += square (a[(size_t) i] - b[(size_t) i]);
            return d;
        }

        /** Die zwei wichtigsten Richtungen einer Punktwolke (Potenzmethode) und die Lage jedes Punkts darauf. */
        std::vector<Point> project (const std::vector<const Features*>& in)
        {
            const auto n = in.size();
            std::vector<Point> out (n);
            if (n < 3)
            {
                for (size_t i = 0; i < n; ++i) out[i] = { (float) i, 0.0f };
                return out;
            }
            Features mean {};
            for (auto* f : in)
                for (int k = 0; k < numFeatures; ++k) mean[(size_t) k] += (*f)[(size_t) k] / (float) n;

            std::array<Features, 2> axes {};
            for (int a = 0; a < 2; ++a)
            {
                auto& v = axes[(size_t) a];
                for (int k = 0; k < numFeatures; ++k) v[(size_t) k] = std::sin ((float) (k + 1) * (a == 0 ? 1.7f : 2.9f));
                for (int iteration = 0; iteration < 24; ++iteration)
                {
                    if (a == 1)
                    {
                        float dot = 0.0f;
                        for (int k = 0; k < numFeatures; ++k) dot += v[(size_t) k] * axes[0][(size_t) k];
                        for (int k = 0; k < numFeatures; ++k) v[(size_t) k] -= dot * axes[0][(size_t) k];
                    }
                    Features next {};
                    for (auto* f : in)
                    {
                        float dot = 0.0f;
                        for (int k = 0; k < numFeatures; ++k) dot += ((*f)[(size_t) k] - mean[(size_t) k]) * v[(size_t) k];
                        for (int k = 0; k < numFeatures; ++k) next[(size_t) k] += dot * ((*f)[(size_t) k] - mean[(size_t) k]);
                    }
                    float length = 0.0f;
                    for (auto x : next) length += x * x;
                    length = std::sqrt (length);
                    if (length < 1.0e-9f) break;
                    for (int k = 0; k < numFeatures; ++k) v[(size_t) k] = next[(size_t) k] / length;
                }
            }
            for (size_t i = 0; i < n; ++i)
                for (int k = 0; k < numFeatures; ++k)
                {
                    const float x = (*in[i])[(size_t) k] - mean[(size_t) k];
                    out[i].x += x * axes[0][(size_t) k];
                    out[i].y += x * axes[1][(size_t) k];
                }
            return out;
        }

        /** Rang statt Wert: gleichmäßig von -1 bis 1, Ausreißer ziehen nichts auseinander. */
        void toRanks (std::vector<Point>& p)
        {
            for (int axis = 0; axis < 2; ++axis)
            {
                std::vector<int> o (p.size());
                for (size_t i = 0; i < o.size(); ++i) o[i] = (int) i;
                const auto value = [&p, axis] (int i) -> float& { return axis == 0 ? p[(size_t) i].x : p[(size_t) i].y; };
                std::sort (o.begin(), o.end(), [&value] (int a, int b) { return value (a) != value (b) ? value (a) < value (b) : a < b; });
                std::vector<float> rank (p.size());
                for (size_t i = 0; i < o.size(); ++i) rank[(size_t) o[i]] = ((float) i + 0.5f) / (float) o.size() * 2.0f - 1.0f;
                for (size_t i = 0; i < rank.size(); ++i) value ((int) i) = rank[i];
            }
        }

        constexpr float spacing = 21.5f, islandGap = 36.0f, labelRoom = 34.0f;

        /** Punkte einer Insel so weit auseinanderschieben, dass jeder einzeln zu treffen ist. Raster statt aller Paare, damit auch Tausende gehen. */
        void relax (std::vector<Point>& p, float radius, const std::function<bool()>& stop)
        {
            const int n = (int) p.size(), rounds = n > 4000 ? 60 : n > 800 ? 140 : 320;
            const int side = jmax (1, (int) std::ceil (2.0f * radius / spacing) + 2);
            std::vector<int> head ((size_t) (side * side)), next ((size_t) n);
            for (int round = 0; round < rounds; ++round)
            {
                if ((round & 15) == 0 && stop && stop()) return;
                std::fill (head.begin(), head.end(), -1);
                const auto cell = [&] (float v) { return jlimit (0, side - 1, (int) ((v + radius) / spacing) + 1); };
                for (int i = 0; i < n; ++i)
                {
                    const auto c = (size_t) (cell (p[(size_t) i].y) * side + cell (p[(size_t) i].x));
                    next[(size_t) i] = head[c];
                    head[c] = i;
                }
                for (int i = 0; i < n; ++i)
                {
                    auto& a = p[(size_t) i];
                    const int cx = cell (a.x), cy = cell (a.y);
                    for (int y = jmax (0, cy - 1); y <= jmin (side - 1, cy + 1); ++y)
                        for (int x = jmax (0, cx - 1); x <= jmin (side - 1, cx + 1); ++x)
                            for (int j = head[(size_t) (y * side + x)]; j >= 0; j = next[(size_t) j])
                            {
                                if (j <= i) continue;
                                auto& b = p[(size_t) j];
                                float dx = a.x - b.x, dy = a.y - b.y, d = std::sqrt (dx * dx + dy * dy);
                                if (d >= spacing) continue;
                                if (d < 0.01f) { dx = std::sin ((float) (i * 7 + j)); dy = std::cos ((float) (i * 7 + j)); d = 1.0f; }
                                const float push = (spacing - d) * 0.3f / d;
                                a.x += dx * push; a.y += dy * push;
                                b.x -= dx * push; b.y -= dy * push;
                            }
                }
                for (auto& a : p)
                    if (const float d = std::sqrt (a.x * a.x + a.y * a.y); d > radius)
                    {
                        a.x *= radius / d;
                        a.y *= radius / d;
                    }
            }
        }
    }

    //==============================================================================
    bool analyse (std::vector<float> x, Features& out)
    {
        static const Tables t;
        float peak = 0.0f;
        for (auto v : x) peak = jmax (peak, std::abs (v));
        if (! (peak > 1.0e-5f) || ! std::isfinite (peak)) return false;
        if (x.size() > (size_t) (3.0 * rate)) x.resize ((size_t) (3.0 * rate));
        if (x.size() < (size_t) size) x.resize ((size_t) size, 0.0f);
        for (auto& v : x) v /= peak;

        dsp::FFT fft (order);
        const int frames = 1 + ((int) x.size() - size) / hop;
        std::vector<float> buffer ((size_t) (2 * size)), power ((size_t) bins);
        std::vector<std::array<float, numCepstra>> cepstra ((size_t) frames);
        std::vector<double> energy ((size_t) frames);
        double total = 0.0, centroid = 0.0, flatness = 0.0;

        for (int f = 0; f < frames; ++f)
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            for (int i = 0; i < size; ++i) buffer[(size_t) i] = x[(size_t) (f * hop + i)] * t.window[(size_t) i];
            fft.performRealOnlyForwardTransform (buffer.data(), true);
            double sum = 0.0, weighted = 0.0, logs = 0.0;
            for (int k = 0; k < bins; ++k)
            {
                const float p = square (buffer[(size_t) (2 * k)]) + square (buffer[(size_t) (2 * k + 1)]);
                power[(size_t) k] = p;
                sum += p;
                weighted += p * k * rate / size;
                logs += std::log ((double) p + 1.0e-9);
            }
            std::array<float, numBands> bands {};
            for (int b = 0; b < numBands; ++b)
            {
                float s = 0.0f;
                const auto* w = t.bands.data() + b * bins;
                for (int k = 0; k < bins; ++k) s += w[k] * power[(size_t) k];
                bands[(size_t) b] = std::log (s + 1.0e-6f);
            }
            for (int c = 0; c < numCepstra; ++c)
            {
                float s = 0.0f;
                for (int b = 0; b < numBands; ++b) s += t.cosine[(size_t) (c * numBands + b)] * bands[(size_t) b];
                cepstra[(size_t) f][(size_t) c] = s;
            }
            // nach Energie gewichtet: laute Stellen zählen, der leise Ausklang kaum
            energy[(size_t) f] = sum;
            total += sum;
            centroid += sum * (weighted / (sum + 1.0e-9));
            flatness += sum * (std::exp (logs / bins) / (sum / bins + 1.0e-9));
        }
        if (total <= 0.0) return false;

        std::array<double, numCepstra> mean {}, spread {};
        for (int f = 0; f < frames; ++f)
            for (size_t c = 0; c < (size_t) numCepstra; ++c) mean[c] += energy[(size_t) f] / total * cepstra[(size_t) f][c];
        for (int f = 0; f < frames; ++f)
            for (size_t c = 0; c < (size_t) numCepstra; ++c) spread[c] += energy[(size_t) f] / total * square (cepstra[(size_t) f][c] - mean[c]);

        size_t n = 0;
        for (size_t c = 1; c < (size_t) numCepstra; ++c) out[n++] = (float) mean[c];
        for (size_t c = 0; c < (size_t) numCepstra; ++c) out[n++] = (float) std::sqrt (spread[c]);
        out[n++] = (float) std::log (centroid / total + 1.0);
        out[n++] = (float) (flatness / total);
        for (double part : { 0.5, 0.9, 0.99 })
        {
            double sum = 0.0;
            int f = 0;
            while (f < frames && (sum += energy[(size_t) f]) < part * total) ++f;
            out[n++] = std::log ((float) f + 1.0f);
        }
        for (auto v : out) if (! std::isfinite (v)) return false;
        return true;
    }

    bool analyse (AudioFormatManager& formats, const File& file, Features& out)
    {
        const std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->sampleRate < 4000.0 || reader->numChannels < 1) return false;
        const int n = (int) std::min<int64> (reader->lengthInSamples, (int64) (3.1 * reader->sampleRate));
        if (n < 16) return false;
        AudioBuffer<float> audio ((int) jmin (2u, reader->numChannels), n);
        if (! reader->read (&audio, 0, n, 0, true, true)) return false;
        if (audio.getNumChannels() == 2)
        {
            audio.addFrom (0, 0, audio, 1, 0, n);
            audio.applyGain (0, 0, n, 0.5f);
        }
        std::vector<float> mono;
        if (std::abs (reader->sampleRate - rate) < 1.0)
            mono.assign (audio.getReadPointer (0), audio.getReadPointer (0) + n);
        else
        {
            const double ratio = reader->sampleRate / rate;
            const int wantedSize = jmax (1, (int) ((n - 8) / ratio));
            mono.resize ((size_t) wantedSize);
            LagrangeInterpolator().process (ratio, audio.getReadPointer (0), mono.data(), wantedSize);
        }
        return analyse (std::move (mono), out);
    }

    //==============================================================================
    String Cache::keyFor (const File& f)
    {
        return f.getFullPathName() + "|" + String (f.getSize()) + "|" + String (f.getLastModificationTime().toMilliseconds());
    }

    void Cache::load()
    {
        const ScopedLock sl (lock);
        if (loaded) return;
        loaded = true;
        FileInputStream in (file);
        if (! in.openedOk() || in.readInt() != 0x464b4d31) return;       // "FKM1"
        while (! in.isExhausted())
        {
            const auto key = in.readString();
            Features v {};
            if (in.read (v.data(), (int) sizeof (v)) != (int) sizeof (v)) break;
            values[key] = v;
        }
    }

    void Cache::save()
    {
        const ScopedLock sl (lock);
        if (! dirty || file == File()) return;
        file.getParentDirectory().createDirectory();
        const TemporaryFile temp (file);
        {
            FileOutputStream out (temp.getFile());
            if (! out.openedOk()) return;
            out.writeInt (0x464b4d31);
            for (auto& [key, v] : values)
            {
                out.writeString (key);
                out.write (v.data(), sizeof (v));
            }
        }
        dirty = ! temp.overwriteTargetFileWithTemporary();
    }

    bool Cache::find (const String& key, Features& out) const
    {
        const ScopedLock sl (lock);
        const auto it = values.find (key);
        if (it == values.end()) return false;
        out = it->second;
        return true;
    }

    void Cache::add (const String& key, const Features& v)
    {
        const ScopedLock sl (lock);
        values[key] = v;
        dirty = true;
    }

    //==============================================================================
    Layout arrange (const std::vector<Features>& in, const std::vector<int>& groups, float aspect, const std::function<bool()>& stop)
    {
        Layout out;
        const auto n = in.size();
        out.points.resize (n);
        out.groups = groups;
        out.scaled = in;
        if (n == 0) return out;

        // jede Zahl auf Mittel 0, Streuung 1
        for (size_t k = 0; k < (size_t) numFeatures; ++k)
        {
            double mean = 0.0, var = 0.0;
            for (auto& f : in) mean += f[k] / (double) n;
            for (auto& f : in) var += square (f[k] - mean) / (double) n;
            const double s = var > 1.0e-12 ? 1.0 / std::sqrt (var) : 0.0;
            for (auto& f : out.scaled) f[k] = (float) ((f[k] - mean) * s);
        }

        // typischer Abstand aus einer Stichprobe
        {
            Random random (7);
            std::vector<float> d;
            for (int i = 0; i < 4000 && n > 1; ++i)
                d.push_back (distance2 (out.scaled[(size_t) random.nextInt ((int) n)], out.scaled[(size_t) random.nextInt ((int) n)]));
            if (! d.empty())
            {
                std::nth_element (d.begin(), d.begin() + (int) d.size() / 2, d.end());
                out.penalty = 0.4f * std::sqrt (d[d.size() / 2]);
            }
        }

        std::map<int, std::vector<int>> members;
        for (size_t i = 0; i < n; ++i) members[groups[i]].push_back ((int) i);

        // Inseln: Lage zuerst nach Klang, dann auseinanderschieben, bis sich keine berührt
        std::vector<Features> centres;
        double area = 0.0;
        for (auto& [group, list] : members)
        {
            Features c {};
            for (int i : list)
                for (size_t k = 0; k < (size_t) numFeatures; ++k) c[k] += out.scaled[(size_t) i][k] / (float) list.size();
            centres.push_back (c);
            Island island;
            island.group = group;
            island.count = (int) list.size();
            island.radius = jmax (34.0f, 13.2f * std::sqrt ((float) list.size()) + 17.0f);
            area += square ((double) island.radius + islandGap * 0.5) * MathConstants<double>::pi;
            out.islands.push_back (island);
        }
        std::vector<const Features*> refs;
        for (auto& c : centres) refs.push_back (&c);
        auto start = project (refs);
        toRanks (start);

        // So viel Platz, wie die Inseln brauchen: erst knapp versuchen, bei Überlappung vergrößern
        const int count = (int) out.islands.size();
        float h = (float) std::sqrt (area / 0.72 / aspect), w = h * aspect;
        for (int attempt = 0; attempt < 14; ++attempt)
        {
            if (stop && stop()) return out;
            for (auto& i : out.islands)
            {
                w = jmax (w, 2.0f * i.radius + 40.0f);
                h = jmax (h, 2.0f * i.radius + 40.0f + labelRoom);
            }
            std::vector<Point> p ((size_t) count), home;
            for (int i = 0; i < count; ++i)
                p[(size_t) i] = { (0.5f + 0.4f * start[(size_t) i].x) * w, (0.5f + 0.4f * start[(size_t) i].y) * h };
            home = p;
            float worst = 0.0f;
            for (int round = 0; round < 900; ++round)
            {
                worst = 0.0f;
                for (int a = 0; a < count; ++a)
                    for (int b = a + 1; b < count; ++b)
                    {
                        auto &pa = p[(size_t) a], &pb = p[(size_t) b];
                        float dx = pa.x - pb.x, dy = (pa.y - pb.y) * 0.93f;        // unter jeder Insel steht ihr Name
                        float d = std::sqrt (dx * dx + dy * dy);
                        if (d < 0.01f) { dx = 1.0f; dy = (float) (a - b); d = std::sqrt (dx * dx + dy * dy); }
                        const float over = out.islands[(size_t) a].radius + out.islands[(size_t) b].radius + islandGap - d;
                        if (over <= 0.0f) continue;
                        worst = jmax (worst, over);
                        const float push = over * 0.26f / d;
                        pa.x += dx * push; pa.y += dy * push;
                        pb.x -= dx * push; pb.y -= dy * push;
                    }
                for (int i = 0; i < count; ++i)
                {
                    auto& a = p[(size_t) i];
                    const float r = out.islands[(size_t) i].radius;
                    if (round < 600) { a.x += (home[(size_t) i].x - a.x) * 0.004f; a.y += (home[(size_t) i].y - a.y) * 0.004f; }
                    a.x = jlimit (r + 14.0f, w - r - 14.0f, a.x);
                    a.y = jlimit (r + 14.0f, h - r - 14.0f - labelRoom, a.y);
                }
                if (round > 600 && worst < 0.5f) break;
            }
            for (int i = 0; i < count; ++i) out.islands[(size_t) i].centre = p[(size_t) i];
            if (worst < 6.0f) break;
            w *= 1.07f;
            h *= 1.07f;
        }
        out.width = w;
        out.height = h;

        // Punkte in jeder Insel
        int index = 0;
        for (auto& [group, list] : members)
        {
            if (stop && stop()) return out;
            const auto& island = out.islands[(size_t) index++];
            std::vector<const Features*> f;
            for (int i : list) f.push_back (&out.scaled[(size_t) i]);
            auto p = project (f);
            if (p.size() > 1) toRanks (p); else p[0] = {};
            const float r = island.radius - 13.0f;
            for (auto& a : p)       // Quadrat auf Kreis
            {
                const float x = a.x, y = a.y;
                a = { x * std::sqrt (1.0f - y * y * 0.5f) * r * 0.9f, y * std::sqrt (1.0f - x * x * 0.5f) * r * 0.9f };
            }
            relax (p, r, stop);
            for (size_t i = 0; i < list.size(); ++i)
                out.points[(size_t) list[i]] = { island.centre.x + p[i].x, island.centre.y + p[i].y };
        }
        return out;
    }

    std::vector<int> nearest (const Layout& l, int index, int n, const std::function<bool (int)>& allowed)
    {
        std::vector<std::pair<float, int>> d;
        if (! isPositiveAndBelow (index, (int) l.scaled.size())) return {};
        for (int i = 0; i < (int) l.scaled.size(); ++i)
            if (i != index && (! allowed || allowed (i)))
                d.push_back ({ std::sqrt (distance2 (l.scaled[(size_t) i], l.scaled[(size_t) index])) + (l.groups[(size_t) i] != l.groups[(size_t) index] ? l.penalty : 0.0f), i });
        const auto count = (size_t) jmin (n, (int) d.size());
        std::partial_sort (d.begin(), d.begin() + (int) count, d.end());
        std::vector<int> out;
        for (size_t i = 0; i < count; ++i) out.push_back (d[i].second);
        return out;
    }
}
