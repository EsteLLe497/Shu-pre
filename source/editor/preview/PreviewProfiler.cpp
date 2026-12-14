#include "framework/main.h"
#include "graphics/renderer.h"
#include "editor/preview/PreviewProfiler.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <fstream>
#include <cfloat>

bool PreviewProfiler::initQueries()
{
    auto* device = Renderer::GetDevice();
    const D3D11_QUERY_DESC disjoint{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
    const D3D11_QUERY_DESC timestamp{D3D11_QUERY_TIMESTAMP, 0};
    for (auto& slot : slots)
        if (FAILED(device->CreateQuery(&disjoint, &slot.disjoint)) ||
            FAILED(device->CreateQuery(&timestamp, &slot.begin)) ||
            FAILED(device->CreateQuery(&timestamp, &slot.end)))
            return false;
    return true;
}

// GPUを待たず、完了した値だけ元のフレームに戻す。未取得は0msと区別する。
void PreviewProfiler::collect(Slot& slot)
{
    if (!slot.frame)
        return;
    auto* context = Renderer::GetDeviceContext();
    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT frequency{};
    UINT64 first = 0, lastStamp = 0;
    const UINT flags = D3D11_ASYNC_GETDATA_DONOTFLUSH;
    const auto ready = context->GetData(slot.disjoint.Get(), &frequency, sizeof(frequency), flags);
    if (ready == S_FALSE)
        return;
    const auto beginResult = context->GetData(slot.begin.Get(), &first, sizeof(first), flags);
    const auto endResult = context->GetData(slot.end.Get(), &lastStamp, sizeof(lastStamp), flags);
    if (beginResult == S_FALSE || endResult == S_FALSE)
        return;
    if (FAILED(ready) || FAILED(beginResult) || FAILED(endResult))
    {
        slot.frame = 0;
        available = false;
        return;
    }

    auto& sample = samples[(slot.frame - 1) % limit];
    if (sample.frame == slot.frame && frequency.Frequency && !frequency.Disjoint && first && lastStamp >= first)
        sample.gpu = static_cast<float>((lastStamp - first) * 1000.0 / frequency.Frequency);
    slot.frame = 0;
}

float PreviewProfiler::elapsed()
{
    const auto now = Clock::now();
    const float ms = std::chrono::duration<float, std::milli>(now - last).count();
    last = now;
    return ms;
}

void PreviewProfiler::beginFrame(bool visible)
{
    active = visible && !paused;
    if (!visible)
        return;
    if (!initialized)
    {
        initialized = true;
        available = initQueries();
    }
    if (available)
        for (auto& slot : slots)
            collect(slot);
    if (!active)
        return;
    const auto frame = current.frame + 1;
    current = {};
    current.frame = frame;
    current.interval = ImGui::GetIO().DeltaTime * 1000;
    start = last = Clock::now();
}

void PreviewProfiler::finishUi()
{
    if (active)
        current.ui = elapsed();
}

void PreviewProfiler::finishBackup()
{
    if (active)
        current.backup = elapsed();
}

void PreviewProfiler::finishPerformance()
{
    if (active)
        current.performance = elapsed();
}

void PreviewProfiler::finishPose()
{
    if (!active)
        return;
    current.pose = elapsed();
    if (!available)
        return;
    for (auto& slot : slots)
    {
        if (slot.frame)
            continue;
        recording = &slot;
        auto* context = Renderer::GetDeviceContext();
        context->Begin(slot.disjoint.Get());
        context->End(slot.begin.Get());
        break;
    }
}

void PreviewProfiler::finishModel()
{
    if (!active)
        return;
    current.draw = elapsed();
    if (recording)
    {
        auto* context = Renderer::GetDeviceContext();
        context->End(recording->end.Get());
        context->End(recording->disjoint.Get());
        recording->frame = current.frame;
        recording = nullptr;
    }
}

namespace
{
    constexpr int warmup = 60;
    constexpr int drain = 8;
}

float PreviewProfiler::benchmarkTime() const
{
    const int playbackFrame = benchmarkFrame - (warmup + limit + drain) - 1;
    return playbackFrame < 0 ? 0.0f : (playbackFrame % 180) / 60.0f;
}

// Warm-up rolls out of the ring. Keep presenting while timestamp queries drain.
void PreviewProfiler::advanceBenchmark()
{
    const int phaseLength = warmup + limit + drain;
    const int step = (benchmarkFrame - 1) % phaseLength + 1;
    if (step == warmup + limit)
        paused = true;
    if (step == phaseLength)
    {
        const bool done = benchmarkFrame == phaseLength * 2;
        const char* path = done ? ".preview-local/playback.csv" : ".preview-local/static.csv";
        if (count != limit || !exportCsv(path))
            PostQuitMessage(1);
        else if (done)
            PostQuitMessage(0);
        count = 0;
        paused = false;
    }
    ++benchmarkFrame;
}

bool PreviewProfiler::exportCsv(const char* path) const
{
    CreateDirectoryA(".preview-local", nullptr);
    std::ofstream out(path);
    out << "frame,interval_ms,preview_cpu_ms,ui_ms,backup_ms,performance_ms,pose_ms,model_cpu_ms,model_gpu_ms,"
           "bones_ms,morph_ms,skin_ms,upload_ms,vertices,bytes\n";
    for (int i = 0; i < count; ++i)
    {
        const auto& s = samples[(current.frame - count + i) % limit];
        out << s.frame << ',' << s.interval << ',' << s.cpu << ',' << s.ui << ',' << s.backup
            << ',' << s.performance << ',' << s.pose << ',' << s.draw << ',';
        if (s.gpu >= 0)
            out << s.gpu;
        const auto& d = s.detail;
        out << ',' << d.bones << ',' << d.morph << ',' << d.skin << ',' << d.upload
            << ',' << d.vertices << ',' << d.bytes << '\n';
    }
    out.close();
    return static_cast<bool>(out);
}

void PreviewProfiler::endFrame(bool& visible)
{
    if (active)
    {
        current.cpu = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
        samples[(current.frame - 1) % limit] = current;
        if (count < limit)
            ++count;
    }
    if (benchmarking())
    {
        advanceBenchmark();
        return;
    }
    if (!visible)
        return;
    ImGui::SetNextWindowSize({460, 540}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(u8"プロファイラー", &visible))
    {
        if (ImGui::Button(paused ? u8"再開" : u8"一時停止"))
            paused = !paused;
        ImGui::SameLine();
        if (ImGui::Button(u8"リセット"))
            count = 0;
        ImGui::SameLine();
        ImGui::BeginDisabled(count == 0);
        if (ImGui::Button(u8"CSV出力"))
            message = exportCsv(".preview-local/profile.csv") ? ".preview-local/profile.csv" : u8"CSVを保存できません。";
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("%d / %d", count, limit);

        if (count > 0)
        {
            std::array<float, limit> intervals{};
            for (int i = 0; i < count; ++i)
                intervals[i] = samples[(current.frame - count + i) % limit].interval;
            ImGui::PlotLines("##Frame", intervals.data(), count, 0, u8"フレーム間隔 (ms)", 0, FLT_MAX, {-1, 74});
            std::sort(intervals.begin(), intervals.begin() + count);
            ImGui::Text("P95 %.2f ms    60 FPS  16.67 ms", intervals[(count * 95 - 1) / 100]);
            const auto row = [&](const char* label, auto field, const char* tip) {
                std::array<float, limit> values;
                float sum = 0;
                int n = 0;
                for (int i = 0; i < count; ++i)
                {
                    const auto& sample = samples[(current.frame - count + i) % limit];
                    const float value = field(sample);
                    if (value < 0)
                        continue;
                    sum += value;
                    values[n++] = value;
                }
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(label);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", tip);
                ImGui::TableNextColumn();
                if (n) ImGui::Text("%.3f", sum / n); else ImGui::TextDisabled("--");
                ImGui::TableNextColumn();
                std::sort(values.begin(), values.begin() + n);
                if (n) ImGui::Text("%.3f", values[(n * 95 - 1) / 100]); else ImGui::TextDisabled("--");
                ImGui::TableNextColumn();
                if (n) ImGui::Text("%.3f", values[n - 1]); else ImGui::TextDisabled("--");
            };
            if (ImGui::BeginTable("Timings", 4, ImGuiTableFlags_RowBg))
            {
                ImGui::TableSetupColumn(u8"区間", ImGuiTableColumnFlags_WidthFixed, 126);
                ImGui::TableSetupColumn(u8"平均 ms");
                ImGui::TableSetupColumn("P95 ms");
                ImGui::TableSetupColumn(u8"最大 ms");
                ImGui::TableHeadersRow();
                row(u8"フレーム", [](const Sample& s) { return s.interval; }, u8"待機を含むフレーム間隔");
                row(u8"CPU 全体", [](const Sample& s) { return s.cpu; }, u8"PreviewScene::Draw 内。プロファイラー描画と Present は除外");
                row(u8"UI", [](const Sample& s) { return s.ui; }, u8"エディタ操作とモデルの切り替え");
                row(u8"自動保存", [](const Sample& s) { return s.backup; }, u8"復旧画面、変更判定、保存処理");
                row(u8"演技", [](const Sample& s) { return s.performance; }, u8"台詞・視線・音声の更新");
                row(u8"姿勢", [](const Sample& s) { return s.pose; }, u8"モーフ・ボーン評価・スキニングを含む");
                row(u8"  ボーン", [](const Sample& s) { return s.detail.bones; }, u8"キー評価と階層行列の更新");
                row(u8"  モーフ", [](const Sample& s) { return s.detail.morph; }, u8"元頂点のコピーと表情・補正の合成");
                row(u8"  スキニング", [](const Sample& s) { return s.detail.skin; }, u8"ウェイト合成と位置・法線の変換");
                row(u8"  頂点書込", [](const Sample& s) { return s.detail.upload; }, u8"Map・頂点整形と書込・Unmap のCPU時間");
                row(u8"描画 CPU", [](const Sample& s) { return s.draw; }, u8"モデルと輪郭の描画命令");
                row(u8"描画 GPU", [](const Sample& s) { return s.gpu; }, u8"モデルと輪郭のみ。未取得のフレームを除外");
                ImGui::EndTable();
                ImGui::Text(u8"%u 頂点    %.2f MiB / frame", current.detail.vertices, current.detail.bytes / 1048576.0f);
            }
        }
        if (initialized && !available)
            ImGui::TextDisabled(u8"GPU計測非対応");
        if (message)
            ImGui::TextWrapped("%s", message);
    }
    ImGui::End();
}
