#pragma once

#include <string>

struct PreviewControls;

class PreviewWorkspace
{
public:
    enum Panel { Assets = 1, Inspector = 2, Timeline = 4, Stage = 8, Scene = 16 };
    struct Rect
    {
        float x = 0, y = 0, w = 0, h = 0;
        bool contains(float px, float py) const;
    };
    void menu(PreviewControls& controls);
    void reset(PreviewControls& controls);
    void focus() { m_focus = !m_focus; }
    void frame(PreviewControls& controls);
    void toggle(int panel, bool& show);
    bool visible(int panel) const { return (m_visible & panel) != 0; }
    bool begin(int panel, PreviewControls& controls);
    Rect view() const { return m_bounds[Scene]; }

private:
    static constexpr int nodeCount = 9; // Five leaves and four dividers.
    struct Node
    {
        int tabs = -1, active = 0;
        int first = 0, second = 0;
        bool vertical = false;
        float ratio = 0.5f;
    };
    Node m_nodes[nodeCount];
    Rect m_bounds[Scene+1], m_float[Scene+1], m_area;
    int m_shown = Scene-1, m_visible = 0, m_drag = 0, m_resize = 0, m_divider = -1;
    float m_x = 0, m_y = 0;
    bool m_ready = false, m_focus = false;
    std::string m_saved;

    int find(int panel) const;
    int allocate() const;
    void dock(int panel, int target, int side);
    int shown(int index) const;
    void arrange(int index, Rect area, bool interact);
    void drop();
    std::string encode(const PreviewControls& controls) const;
    bool load(int slot, PreviewControls& controls);
    bool save(int slot, const PreviewControls& controls);
};
