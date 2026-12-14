#include "framework/main.h"
#include "framework/RuntimeProfiler.h"
#include "framework/manager.h"
#include "graphics/renderer.h"
#include "graphics/animation/PoseMetrics.h"
#include "heroine/Heroine.h"
#include "title/TitleLandscape.h"
#include "title/TitleTrain.h"
#include "scenes/Game.h"
#include "imgui/imgui.h"
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>

namespace RuntimeProfiler
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using Query = Microsoft::WRL::ComPtr<ID3D11Query>;
        constexpr int capacity = 240;
        constexpr int passCount = static_cast<int>(Pass::count);
        constexpr int maxMarks = 40;
        struct Label { const char* key; const char* name; };
        constexpr Label labels[] = {
            {"setup", u8"描画準備"}, {"shadow", u8"影"}, {"world", u8"地形・物体"},
            {"train", u8"車内"}, {"heroine", u8"ヒロイン描画"}, {"terrain", u8"田・海・トンネル"},
            {"scenery", u8"車窓の景物"}, {"sky", u8"空"}, {"vegetation", u8"植生登録"},
            {"wildlife", u8"生き物"}, {"batch", u8"景物一括描画"}, {"birds", u8"鳥"},
            {"alpha", u8"半透明"}, {"water", u8"水面"}, {"atmosphere", u8"大気・光芒"},
            {"shafts", u8"木漏れ日"}, {"ao", u8"AO・ぼかし"}, {"bloom", u8"ブルーム"},
            {"post", u8"最終合成"}, {"ui", u8"UI"}
        };
        static_assert(std::size(labels) == passCount);
        using Times = std::array<float, passCount>;
        struct Frame
        {
            unsigned long long id = 0;
            const char* scene = "";
            float interval = 0, update = 0, draw = 0, present = 0, gpu = -1;
            bool occluded = false;
            PoseMetrics pose;
            float heroine = 0;
            Times cpuPass{}, gpuPass{};
        };

        // Record boundaries in submission order. A pass may recur within one frame.
        struct Batch
        {
            Query frequency;
            std::array<Query, maxMarks> stamps;
            std::array<Pass, maxMarks> passes{};
            int marks = 0;
            unsigned long long id = 0;
        };
        std::array<Batch, 8> batches;
        std::array<Frame, capacity> history;
        Batch* recording = nullptr;
        Frame frame;
        Clock::time_point updateStart, heroineStart, drawStart, boundary, presentStart;
        Pass currentPass = Pass::setup;
        int count = 0;
        unsigned long long serial = 0;
        bool visible = false, active = false, initialized = false, supported = false;
        const char* status = "";

        bool createQueries()
        {
            auto* device = Renderer::GetDevice();
            const D3D11_QUERY_DESC frequency{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
            const D3D11_QUERY_DESC timestamp{D3D11_QUERY_TIMESTAMP, 0};
            for (auto& b : batches)
            {
                if (FAILED(device->CreateQuery(&frequency, &b.frequency))) return false;
                for (auto& q : b.stamps)
                    if (FAILED(device->CreateQuery(&timestamp, &q))) return false;
            }
            return true;
        }

        // Never wait for a query or attribute a late result to a reused slot.
        void collect(Batch& b)
        {
            if (!b.id) return;
            auto* context = Renderer::GetDeviceContext();
            constexpr UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
            const auto result = context->GetData(b.frequency.Get(), &clock, sizeof(clock), flags);
            if (result == S_FALSE) return;
            auto& target = history[b.id % capacity];
            if (FAILED(result) || clock.Disjoint || !clock.Frequency || target.id != b.id)
            {
                b.id = 0;
                return;
            }
            Times times{};
            UINT64 previous = 0;
            float total = 0;
            for (int i = 0; i < b.marks; ++i)
            {
                UINT64 stamp = 0;
                const auto ready = context->GetData(b.stamps[i].Get(), &stamp, sizeof(stamp), flags);
                if (ready == S_FALSE) return;
                if (FAILED(ready) || stamp < previous)
                {
                    b.id = 0;
                    return;
                }
                if (i > 0)
                {
                    const float ms = static_cast<float>((stamp - previous) * 1000.0 / clock.Frequency);
                    times[static_cast<int>(b.passes[i - 1])] += ms;
                    total += ms;
                }
                previous = stamp;
            }
            target.gpuPass = times;
            target.gpu = total;
            b.id = 0;
        }

        void mark(Pass pass)
        {
            if (!recording) return;
            if (recording->marks == maxMarks)
            {
                Renderer::GetDeviceContext()->End(recording->frequency.Get());
                recording = nullptr;
                return;
            }
            const int i = recording->marks++;
            recording->passes[i] = pass;
            Renderer::GetDeviceContext()->End(recording->stamps[i].Get());
        }

        float ms(Clock::time_point start, Clock::time_point end)
        {
            return std::chrono::duration<float, std::milli>(end - start).count();
        }

        const Frame& sample(int i)
        {
            return history[(serial - count + 1 + i) % capacity];
        }

        bool save(const char* path)
        {
            CreateDirectoryA(".runtime-local", nullptr);
            std::ofstream out(path);
            out << "frame,scene,width,height,interval_ms,update_ms,draw_ms,present_ms,gpu_ms,"
                   "heroine_update_ms,bones_ms,morph_ms,skin_ms,upload_ms,vertices,occluded";
            for (const auto& label : labels) out << ',' << label.key << "_cpu_ms";
            for (const auto& label : labels) out << ',' << label.key << "_gpu_ms";
            out << '\n';
            for (int i = 0; i < count; ++i)
            {
                const auto& s = sample(i);
                out << s.id << ',' << s.scene << ',' << renderWidth() << ',' << renderHeight()
                    << ',' << s.interval << ',' << s.update << ',' << s.draw << ',' << s.present << ',';
                if (s.gpu >= 0) out << s.gpu;
                out << ',' << s.heroine << ',' << s.pose.bones << ',' << s.pose.morph
                    << ',' << s.pose.skin << ',' << s.pose.upload << ',' << s.pose.vertices << ',' << s.occluded;
                for (float t : s.cpuPass) out << ',' << t;
                for (float t : s.gpuPass)
                {
                    out << ',';
                    if (s.gpu >= 0) out << t;
                }
                out << '\n';
            }
            out.close();
            return static_cast<bool>(out);
        }

        struct Phase
        {
            TitleLandscape::DebugRoute mode;
            const char* path;
            Pass omit = Pass::count;
            bool timestamps = true;
        };
        using Route = TitleLandscape::DebugRoute;
        constexpr Phase phases[] = {
            { Route::fields, ".runtime-local/fields.csv" },
            { Route::coast, ".runtime-local/coast.csv" },
            { Route::tunnel, ".runtime-local/tunnel.csv" },
            { Route::automatic, ".runtime-local/game.csv" },
            { Route::automatic, ".runtime-local/no-plants.csv", Pass::vegetation },
            { Route::automatic, ".runtime-local/no-water.csv", Pass::water },
            { Route::automatic, ".runtime-local/no-batch.csv", Pass::batch },
            { Route::automatic, ".runtime-local/no-queries.csv", Pass::count, false },
            { Route::automatic, ".runtime-local/recheck.csv" }
        };
        constexpr int warmup = 90, drain = 8;
        bool benchmark = false;
        int phase = 0, step = 0;

        void advance()
        {
            if (++step < warmup + capacity + drain) return;
            if (count != capacity || !save(phases[phase].path))
            {
                PostQuitMessage(1);
                return;
            }
            count = step = 0;
            if (++phase == std::size(phases))
                PostQuitMessage(0);
            else if (phases[phase - 1].mode != Route::automatic && phases[phase].mode == Route::automatic)
                Manager::ChangeScene<Game>(0);
        }
    }

    void init()
    {
        char value[2]{};
        benchmark = GetEnvironmentVariableA("SHUPRE_RUNTIME_BENCHMARK", value, sizeof(value)) == 1 && value[0] == '1';
    }

    void shutdown()
    {
        recording = nullptr;
        for (auto& b : batches) b = {};
        active = visible = initialized = supported = benchmark = false;
        phase = step = count = 0;
    }

    void beginUpdate(float seconds)
    {
        active = false;
        if (Manager::isLoading() || (!visible && !benchmark)) return;
        auto* landscape = Manager::GetGameObj<TitleLandscape>();
        if (benchmark)
        {
            if (phase >= std::size(phases)) return;
            if (phases[phase].mode == Route::automatic)
            {
                if (!Manager::currentScene<Game>()) return;
            }
            else
            {
                if (!landscape) return;
                landscape->setDebugRoute(phases[phase].mode);
            }
        }
        if (!initialized)
        {
            supported = createQueries();
            initialized = true;
        }
        if (supported)
            for (auto& batch : batches) collect(batch);
        if (benchmark && step >= warmup + capacity) return;

        active = true;
        frame = {};
        frame.id = serial + 1;
        constexpr const char* scenes[] = {"fields", "tunnel", "exit", "coast"};
        frame.scene = landscape ? scenes[static_cast<int>(landscape->section())] : "game";
        frame.interval = seconds * 1000;
        updateStart = Clock::now();
    }

    PoseMetrics* beginHeroine()
    {
        if (!active) return nullptr;
        heroineStart = Clock::now();
        return &frame.pose;
    }

    void endHeroine()
    {
        if (active) frame.heroine += ms(heroineStart, Clock::now());
    }

    void beginDraw()
    {
        if (!active) return;
        drawStart = boundary = Clock::now();
        frame.update = ms(updateStart, drawStart);
        currentPass = Pass::setup;
        if (!supported || (benchmark && !phases[phase].timestamps)) return;
        for (auto& batch : batches)
        {
            if (batch.id) continue;
            recording = &batch;
            batch.marks = 0;
            Renderer::GetDeviceContext()->Begin(batch.frequency.Get());
            mark(currentPass);
            break;
        }
    }

    void beginPass(Pass pass)
    {
        if (!active || pass == currentPass) return;
        const auto now = Clock::now();
        frame.cpuPass[static_cast<int>(currentPass)] += ms(boundary, now);
        boundary = now;
        currentPass = pass;
        mark(pass);
    }

    void beginObject(GameObject* object)
    {
        if (!active) return;
        if (dynamic_cast<Heroine*>(object)) beginPass(Pass::heroine);
        else if (dynamic_cast<TitleTrain*>(object)) beginPass(Pass::train);
        else if (dynamic_cast<TitleLandscape*>(object)) beginPass(Pass::terrain);
        else beginPass(Pass::world);
    }

    void endDraw()
    {
        if (!active) return;
        mark(currentPass);
        if (recording)
        {
            Renderer::GetDeviceContext()->End(recording->frequency.Get());
            recording->id = frame.id;
            recording = nullptr;
        }
        presentStart = Clock::now();
        frame.cpuPass[static_cast<int>(currentPass)] += ms(boundary, presentStart);
        frame.draw = ms(drawStart, presentStart);
    }

    void noteOcclusion()
    {
        if (active) frame.occluded = true;
    }

    bool omitPass(Pass pass)
    {
        return benchmark && phase < std::size(phases) && phases[phase].omit == pass;
    }

    void endPresent()
    {
        const bool measured = active;
        if (active)
        {
            frame.present = ms(presentStart, Clock::now());
            history[++serial % capacity] = frame;
            if (count < capacity) ++count;
            active = false;
        }
        if (benchmark && phase < std::size(phases) && (measured || step >= warmup + capacity))
            advance();
    }

    void overlay()
    {
        if (benchmark) return;
        if (ImGui::IsKeyPressed(ImGuiKey_F8, false))
        {
            visible = !visible;
            count = 0;
            status = "";
        }
        if (!visible) return;
        if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) count = 0;
        if (count && ImGui::IsKeyPressed(ImGuiKey_F9, false))
            status = save(".runtime-local/profile.csv") ? ".runtime-local/profile.csv" : u8"保存失敗";

        ImGui::SetNextWindowPos({14, 14}, ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.91f);
        ImGui::Begin("Runtime##Profiler", nullptr, ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoSavedSettings);
        ImGui::Text(u8"F8 計測終了   F7 リセット   F9 CSV   %d / %d", count, capacity);
        if (count)
        {
            std::array<float, capacity> intervals{};
            float update = 0, draw = 0, present = 0, gpu = 0, total = 0;
            float heroine = 0, skin = 0;
            Times cpuSum{}, gpuSum{};
            int valid = 0, hidden = 0;
            for (int i = 0; i < count; ++i)
            {
                const auto& s = sample(i);
                if (s.occluded) ++hidden;
                intervals[i] = s.interval;
                total += s.interval;
                update += s.update;
                heroine += s.heroine;
                skin += s.pose.skin;
                draw += s.draw;
                present += s.present;
                if (s.gpu >= 0)
                {
                    ++valid;
                    gpu += s.gpu;
                }
                for (int j = 0; j < passCount; ++j)
                {
                    cpuSum[j] += s.cpuPass[j];
                    gpuSum[j] += s.gpuPass[j];
                }
            }
            std::sort(intervals.begin(), intervals.begin() + count);
            ImGui::Text("%.1f FPS    P95 %.2f ms    %s", total > 0 ? 1000 * count / total : 0,
                intervals[(count * 95 - 1) / 100], sample(count - 1).scene);
            ImGui::Text(u8"更新 %.2f   描画 %.2f   Present %.2f ms", update/count, draw/count, present/count);
            ImGui::Text(u8"ヒロイン更新 %.2f   うちスキニング %.2f ms", heroine/count, skin/count);
            if (valid) ImGui::Text(u8"GPU %.2f ms   (%d)", gpu/valid, valid);
            else ImGui::TextDisabled(u8"GPU --");
            if (hidden) ImGui::TextDisabled(u8"非表示待機 %d フレーム", hidden);
            if (ImGui::BeginTable("passes", 3, ImGuiTableFlags_RowBg, {345, 0}))
            {
                ImGui::TableSetupColumn(u8"区間", ImGuiTableColumnFlags_WidthFixed, 142);
                ImGui::TableSetupColumn("CPU ms");
                ImGui::TableSetupColumn("GPU ms");
                ImGui::TableHeadersRow();
                for (int j = 0; j < passCount; ++j)
                {
                    if (cpuSum[j] == 0 && gpuSum[j] == 0) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(labels[j].name);
                    ImGui::TableNextColumn();
                    ImGui::Text("%.3f", cpuSum[j]/count);
                    ImGui::TableNextColumn();
                    if (valid) ImGui::Text("%.3f", gpuSum[j]/valid);
                    else ImGui::TextDisabled("--");
                }
                ImGui::EndTable();
            }
        }
        if (*status) ImGui::TextUnformatted(status);
        ImGui::End();
    }
}
