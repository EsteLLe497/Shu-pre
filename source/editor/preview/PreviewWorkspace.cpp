#include "framework/main.h"
#include "editor/preview/PreviewPanel.h"
#include "imgui/imgui.h"
#include <fstream>
#include <sstream>
#include <cmath>
#include <algorithm>

namespace
{
    using Rect = PreviewWorkspace::Rect;
    constexpr int panels[] = { 1, 2, 4, 8 };
    constexpr float gap = 6;
    const char* files[] = { "preview-workspace-last.local.ini", "preview-workspace-1.local.ini",
        "preview-workspace-2.local.ini", "preview-workspace-3.local.ini" };

    int flags(const PreviewControls& c)
    {
        return c.showAssets + 2 * c.showInspector + 4 * c.showTimeline + 8 * c.showStage;
    }

    void notify(PreviewControls& c, const char* message)
    {
        c.notice = message;
        c.noticeUntil = ImGui::GetTime() + 3;
    }

    void fill(Rect r, ImU32 color, bool front = false)
    {
        auto* draw = front ? ImGui::GetForegroundDrawList() : ImGui::GetBackgroundDrawList();
        draw->AddRectFilled({r.x,r.y}, {r.x+r.w,r.y+r.h}, color);
    }
}

bool PreviewWorkspace::Rect::contains(float px, float py) const
{
    return px >= x && px < x+w && py >= y && py < y+h;
}

void PreviewWorkspace::reset(PreviewControls& c)
{
    for (auto& node : m_nodes) node = {};
    m_nodes[0] = { 0, 0, 1, 2, true, 0.66f };
    m_nodes[1] = { 0, 0, 3, 4, false, 0.23f };
    m_nodes[2] = { Timeline, Timeline };
    m_nodes[3] = { Assets | Stage, Assets };
    m_nodes[4] = { 0, 0, 5, 6, false, 0.58f };
    m_nodes[5] = { Scene, Scene };
    m_nodes[6] = { Inspector, Inspector };
    c.showStage = c.showInspector = c.showAssets = c.showTimeline = true;
    m_focus = false;
    m_drag = m_resize = 0;
    m_divider = -1;
}

int PreviewWorkspace::find(int panel) const
{
    for (int i = 0; i < nodeCount; ++i)
        if (m_nodes[i].tabs > 0 && (m_nodes[i].tabs & panel)) return i;
    return -1;
}

int PreviewWorkspace::allocate() const
{
    for (int i = 1; i < nodeCount; ++i)
        if (m_nodes[i].tabs < 0) return i;
    return -1;
}

void PreviewWorkspace::dock(int panel, int target, int side)
{
    const int src = find(panel);
    if (src >= 0)
    {
        auto& n = m_nodes[src];
        n.tabs &= ~panel;
        if (n.tabs) n.active = n.tabs & -n.tabs;
        else
        {
            for (auto& parent : m_nodes)
            {
                if (parent.tabs || (parent.first != src && parent.second != src)) continue;
                const int other = parent.first == src ? parent.second : parent.first;
                parent = m_nodes[other];
                m_nodes[other] = n = {};
                break;
            }
        }
    }
    // Removing a leaf can move its sibling, so resolve the target again.
    if (!target) return;
    auto& dst = m_nodes[find(target)];
    if (!side)
    {
        dst.tabs |= panel;
        dst.active = panel;
        return;
    }
    const int a = allocate();
    m_nodes[a] = dst;
    const int b = allocate();
    m_nodes[b] = { panel, panel };
    const bool before = side == 1 || side == 3;
    dst = { 0, 0, before ? b : a, before ? a : b, side >= 3, before ? 0.36f : 0.64f };
}

std::string PreviewWorkspace::encode(const PreviewControls& c) const
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << "Preview2 " << flags(c) << ' ' << c.showGrid << ' ' << c.showWorldAxes << ' ' << c.gridSpacing << '\n';
    auto emit = [&](auto& self, int i) -> void
    {
        const auto& n = m_nodes[i];
        out << n.tabs << ' ';
        if (n.tabs) out << n.active << '\n';
        else
        {
            out << n.vertical << ' ' << n.ratio << '\n';
            self(self,n.first);
            self(self,n.second);
        }
    };
    emit(emit,0);
    for (int id : panels)
        if (find(id) < 0)
        {
            const auto r = m_float[id];
            out << r.x << ' ' << r.y << ' ' << r.w << ' ' << r.h << '\n';
        }
    return out.str();
}

bool PreviewWorkspace::save(int slot, const PreviewControls& c)
{
    const auto data = encode(c);
    const std::string temp = std::string(files[slot]) + "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    std::ofstream out(temp);
    out << data;
    out.close();
    if (!out || !MoveFileExA(temp.c_str(), files[slot], MOVEFILE_REPLACE_EXISTING))
    {
        DeleteFileA(temp.c_str());
        return false;
    }
    if (!slot) m_saved = data;
    return true;
}

bool PreviewWorkspace::load(int slot, PreviewControls& c)
{
    std::ifstream in(files[slot]);
    in.imbue(std::locale::classic());
    std::string version;
    int mask;
    bool grid, axes;
    float spacing;
    if (!(in >> version >> mask >> grid >> axes >> spacing) ||
        (version != "Preview1" && version != "Preview2") ||
        mask < 0 || mask > (version == "Preview1" ? 7 : Scene-1) || !(spacing >= 0.05f && spacing <= 1)) return false;

    const bool legacy = version == "Preview1";
    PreviewWorkspace next;
    int count = 0, seen = 0;
    auto parse = [&](auto& self) -> bool
    {
        if (count >= nodeCount) return false;
        auto& n = next.m_nodes[count++];
        if (!(in >> n.tabs) || n.tabs < 0 || n.tabs > (legacy ? 8 : Scene)) return false;
        if (n.tabs)
        {
            if (legacy && n.tabs == 8)
            {
                if (!(in >> n.active) || n.active != 8 || (seen & Scene)) return false;
                n.tabs = n.active = Scene;
                seen |= Scene;
                return true;
            }
            if (seen & n.tabs) return false;
            seen |= n.tabs;
            return (in >> n.active) && n.active > 0 && (n.tabs & n.active) && !(n.active & (n.active-1));
        }
        if (!(in >> n.vertical >> n.ratio) || !(n.ratio > 0 && n.ratio < 1)) return false;
        n.first = count;
        if (!self(self)) return false;
        n.second = count;
        return self(self);
    };
    if (!parse(parse) || !(seen & Scene)) return false;
    if (legacy)
    {
        // The original model pane also contained stage settings.
        const int assets = next.find(Assets);
        if (assets >= 0)
        {
            next.m_nodes[assets].tabs |= Stage;
            if (mask & Assets) mask |= Stage;
        }
        else next.m_float[Stage] = {0.05f,0.15f,0.25f,0.50f};
        seen |= Stage;
    }
    for (int id : panels)
        if (!(seen & id))
        {
            auto& r = next.m_float[id];
            if (!(in >> r.x >> r.y >> r.w >> r.h) || !(r.x >= 0 && r.x <= 1 && r.y >= 0 &&
                r.y <= 1 && r.w > 0 && r.w <= 1 && r.h > 0 && r.h <= 1)) return false;
        }
    if (in >> version) return false;
    next.m_ready = true;
    *this = std::move(next);
    c.showStage = (mask & Stage) != 0;
    c.showAssets = (mask & Assets) != 0;
    c.showInspector = (mask & Inspector) != 0;
    c.showTimeline = (mask & Timeline) != 0;
    c.showGrid = grid;
    c.showWorldAxes = axes;
    c.gridSpacing = spacing;
    if (!legacy && !slot) m_saved = encode(c);
    return true;
}

void PreviewWorkspace::menu(PreviewControls& c)
{
    if (!m_ready)
    {
        if (!load(0,c)) reset(c);
        m_ready = true;
    }
    if (!ImGui::BeginMenu(u8"レイアウト")) return;
    ImGui::TextDisabled(u8"見出しをドラッグ");
    ImGui::TextUnformatted(u8"端で分割 / パネル中央でタブ化");
    ImGui::TextUnformatted(u8"3D中央で独立 / Escで中止");
    ImGui::Separator();
    ImGui::TextUnformatted(u8"Shift + ドラッグで自由配置");
    for (int i = 1; i <= 3; ++i)
    {
        char label[64];
        snprintf(label,sizeof(label),u8"作業環境 %d",i);
        if (!ImGui::BeginMenu(label)) continue;
        const bool exists = std::ifstream(files[i]).good();
        if (ImGui::MenuItem(u8"復元",nullptr,false,exists))
            notify(c,load(i,c) ? u8"配置を復元しました" : u8"配置ファイルが不正です");
        if (ImGui::MenuItem(exists ? u8"現在の配置で上書き" : u8"現在の配置を保存"))
            notify(c,save(i,c) ? u8"配置を保存しました" : u8"配置を保存できません");
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem(u8"標準配置に戻す","Ctrl+Shift+R")) reset(c);
    ImGui::TextDisabled(u8"終了時の配置を次回も使用");
    ImGui::EndMenu();
}

int PreviewWorkspace::shown(int index) const
{
    const auto& n = m_nodes[index];
    return n.tabs ? n.tabs & m_shown : shown(n.first) | shown(n.second);
}

void PreviewWorkspace::arrange(int index, Rect r, bool interact)
{
    auto& n = m_nodes[index];
    if (n.tabs)
    {
        const int tabs = n.tabs & m_shown;
        const int active = (tabs & n.active) ? n.active : tabs & -tabs;
        m_visible |= active;
        for (int id = 1; id <= Scene; id *= 2)
            if (tabs & id) m_bounds[id] = r;
        return;
    }
    if (!shown(n.first)) return arrange(n.second,r,interact);
    if (!shown(n.second)) return arrange(n.first,r,interact);

    const auto mouse = ImGui::GetIO().MousePos;
    const float length = fmaxf(2,(n.vertical ? r.h : r.w) - gap);
    const float minimum = fminf(length * 0.45f,n.vertical ? 108.0f : 210.0f);
    if (interact && m_divider == index && ImGui::IsMousePosValid())
        n.ratio = std::clamp(n.vertical ? mouse.y-r.y : mouse.x-r.x,minimum,length-minimum) / length;
    const float cut = floorf(std::clamp(length*n.ratio,minimum,length-minimum));
    Rect a = r, b = r, bar = r;
    if (n.vertical)
    {
        a.h = cut;
        b.y += cut+gap;
        b.h = length-cut;
        bar.y += cut;
        bar.h = gap;
    }
    else
    {
        a.w = cut;
        b.x += cut+gap;
        b.w = length-cut;
        bar.x += cut;
        bar.w = gap;
    }
    if (interact)
    {
        const bool hover = !m_drag && bar.contains(mouse.x,mouse.y) &&
            !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) && !ImGui::IsAnyItemActive();
        if (hover && ImGui::IsMouseClicked(0)) m_divider = index;
        const bool hot = hover || m_divider == index;
        if (hot) ImGui::SetMouseCursor(n.vertical ? ImGuiMouseCursor_ResizeNS : ImGuiMouseCursor_ResizeEW);
        fill(bar,hot ? IM_COL32(68,182,188,255) : IM_COL32(40,55,69,255));
    }
    arrange(n.first,a,interact);
    arrange(n.second,b,interact);
}

void PreviewWorkspace::drop()
{
    const auto mouse = ImGui::GetIO().MousePos;
    if (!m_drag) return;
    const bool release = ImGui::IsMouseReleased(0);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || (!release && !ImGui::IsMouseDown(0)))
    {
        m_drag = 0;
        return;
    }
    if (fabsf(mouse.x-m_x)+fabsf(mouse.y-m_y) > 6 && m_area.contains(mouse.x,mouse.y))
    {
        if (ImGui::GetIO().KeyShift)
        {
            Rect r = m_bounds[m_drag];
            r.w = fminf(r.w,m_area.w);
            r.h = fminf(r.h,m_area.h);
            r.x = std::clamp(mouse.x-(m_x-r.x),0.0f,m_area.w-r.w);
            r.y = std::clamp(mouse.y-(m_y-r.y),m_area.y,m_area.y+m_area.h-r.h);
            fill(r,IM_COL32(52,199,205,90),true);
            ImGui::SetTooltip(u8"自由配置");
            if (release)
            {
                dock(m_drag,0,0);
                m_float[m_drag] = {r.x/m_area.w,(r.y-m_area.y)/m_area.h,r.w/m_area.w,r.h/m_area.h};
                m_drag = 0;
            }
            return;
        }
        for (int id = 1; id <= Scene; id *= 2)
        {
            Rect r = m_bounds[id];
            if (!(m_visible & id) || find(id) < 0 || !r.contains(mouse.x,mouse.y)) continue;
            int target = id;
            if (id == m_drag)
            {
                const int others = m_nodes[find(id)].tabs & m_shown & ~id;
                if (!others) break;
                target = others & -others;
            }
            const float x = (mouse.x-r.x)/r.w, y = (mouse.y-r.y)/r.h;
            const float dx = fminf(x,1-x), dy = fminf(y,1-y);
            int side = 0;
            if (fminf(dx,dy) < 0.25f)
            {
                side = dx < dy ? (x < 0.5f ? 1 : 2) : (y < 0.5f ? 3 : 4);
                if (side <= 2) { if (side == 2) r.x += r.w*0.64f; r.w *= 0.36f; }
                else { if (side == 4) r.y += r.h*0.64f; r.h *= 0.36f; }
            }
            else if (id == Scene)
            {
                target = 0;
                r = m_bounds[m_drag];
                r.w = fminf(m_area.w*0.75f,fmaxf(320,r.w));
                r.h = fminf(m_area.h*0.85f,fmaxf(160,r.h));
                r.x = std::clamp(mouse.x-r.w*0.5f,0.0f,m_area.w-r.w);
                r.y = std::clamp(mouse.y-10,m_area.y,m_area.y+m_area.h-r.h);
            }
            fill(r,IM_COL32(52,199,205,90),true);
            ImGui::SetTooltip("%s",side ? u8"分割" : target ? u8"タブにまとめる" : u8"独立パネル");
            if (release)
            {
                dock(m_drag,target,side);
                if (!target)
                    m_float[m_drag] = {r.x/m_area.w,(r.y-m_area.y)/m_area.h,r.w/m_area.w,r.h/m_area.h};
            }
            break;
        }
    }
    if (release) m_drag = 0;
}

void PreviewWorkspace::toggle(int panel, bool& show)
{
    // An open tab behind another panel should come forward on its shortcut.
    show = !visible(panel);
    m_focus = false;
    const int i = find(panel);
    if (show && i >= 0) m_nodes[i].active = panel;
}

void PreviewWorkspace::frame(PreviewControls& c)
{
    if (!m_ready) { reset(c); m_ready = true; }
    const auto size = ImGui::GetIO().DisplaySize;
    const float top = ImGui::GetFrameHeight();
    m_area = {0,top,fmaxf(size.x,1),fmaxf(size.y-top,1)};
    if (c.performance.openLipTab)
    {
        m_focus = false;
        c.showInspector = c.showTimeline = true;
        const int i = find(Inspector);
        if (i >= 0) m_nodes[i].active = Inspector;
    }
    m_shown = Scene | (m_focus ? 0 : flags(c));
    if (m_resize)
    {
        const auto mouse = ImGui::GetIO().MousePos;
        auto& box = m_float[m_resize];
        const auto r = m_bounds[m_resize];
        if (ImGui::IsMousePosValid())
        {
            box.w = fminf(m_area.w-r.x,fmaxf(220,mouse.x-r.x+m_x))/m_area.w;
            box.h = fminf(m_area.h+top-r.y,fmaxf(120,mouse.y-r.y+m_y))/m_area.h;
        }
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        if (!ImGui::IsMouseDown(0)) m_resize = 0;
    }
    m_visible = 0;
    arrange(0,m_area,false);
    drop();
    m_visible = 0;
    arrange(0,m_area,true);
    if (!ImGui::IsMouseDown(0)) m_divider = -1;
    for (int id : panels)
    {
        if (find(id) >= 0 || !(m_shown & id)) continue;
        m_visible |= id;
        auto r = m_float[id];
        r.w = fminf(m_area.w,fmaxf(220,r.w*m_area.w));
        r.h = fminf(m_area.h,fmaxf(120,r.h*m_area.h));
        r.x = fminf(m_area.w-r.w,r.x*m_area.w);
        r.y = top + fminf(m_area.h-r.h,r.y*m_area.h);
        m_bounds[id] = r;
    }
    if (!ImGui::IsMouseDown(0) && !ImGui::IsAnyItemActive())
    {
        const auto data = encode(c);
        if (data != m_saved && !save(0,c))
        {
            m_saved = data;
            notify(c,u8"配置を自動保存できません");
        }
    }
}

bool PreviewWorkspace::begin(int id, PreviewControls& c)
{
    const int index = find(id);
    const bool floating = index < 0;
    const auto r = m_bounds[id];
    ImGui::SetNextWindowPos({r.x,r.y});
    ImGui::SetNextWindowSize({r.w,r.h});

    const auto options = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_HorizontalScrollbar |
        ImGuiWindowFlags_NoResize | (floating ? 0 : ImGuiWindowFlags_NoBringToFrontOnFocus);
    const bool open = ImGui::Begin(id == Stage ? "##PreviewStage" : id == Assets ? "##PreviewAssets" : id == Inspector ?
        "##PreviewInspector" : "##PreviewTracks",nullptr,options);
    if (floating && open)
    {
        const auto mouse = ImGui::GetIO().MousePos;
        const float x = r.x+r.w, y = r.y+r.h;
        const bool hover = ImGui::IsWindowHovered() && mouse.x >= x-16 && mouse.y >= y-16;
        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect({r.x,r.y},{x,y},false);
        draw->AddTriangleFilled({x-16,y-2},{x-2,y-16},{x-2,y-2},
            hover ? IM_COL32(92,220,216,255) : IM_COL32(55,124,142,255));
        draw->PopClipRect();
        if (hover)
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
            if (ImGui::IsMouseClicked(0))
            {
                m_resize = id;
                m_x = x-mouse.x;
                m_y = y-mouse.y;
            }
        }
    }
    if (open && ImGui::BeginMenuBar())
    {
        const int tabs = floating ? id : m_nodes[index].tabs & m_shown;
        const int count = !!(tabs&Stage) + !!(tabs&Assets) + !!(tabs&Inspector) + !!(tabs&Timeline);
        const float width = fmaxf(30,(r.w-48)/count-8);
        for (int tab : panels)
        {
            if (!(tabs & tab)) continue;
            const char* label = tab == Assets ? u8"素材" : tab == Inspector ? u8"設定" :
                tab == Stage ? u8"表示" : u8"時間";
            if (width >= 100) label = tab == Assets ? u8"アセットブラウザ" : tab == Inspector ?
                u8"インスペクター" : tab == Stage ? u8"ステージ" : u8"タイムライン";
            ImGui::PushStyleColor(ImGuiCol_Button,tab == id ? IM_COL32(30,104,119,255) : IM_COL32(37,48,62,255));
            ImGui::Button(label,{width,ImGui::GetFrameHeight()});
            ImGui::PopStyleColor();
            if (ImGui::IsItemClicked())
            {
                if (!floating) m_nodes[index].active = tab;
                m_drag = tab;
                m_x = ImGui::GetIO().MousePos.x;
                m_y = ImGui::GetIO().MousePos.y;
            }
            if (!m_drag && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
                ImGui::SetTooltip(u8"ドラッグで分割・タブ化・独立");
        }
        if (ImGui::SmallButton("x"))
        {
            bool& show = id == Stage ? c.showStage : id == Assets ? c.showAssets : id == Inspector ? c.showInspector : c.showTimeline;
            show = false;
        }
        ImGui::EndMenuBar();
    }
    return open;
}
