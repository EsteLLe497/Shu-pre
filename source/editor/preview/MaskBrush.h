#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Rasterize only the stroke bounds. Each pixel keeps the nearest triangle's
// dominant vertex so painting a sleeve does not also paint the torso behind it.
class MaskBrush
{
public:
    struct Point { float x, y, z; };
    struct Hit { int mesh = -1; unsigned vertex = 0; float depth = 2; };

    MaskBrush(float ax,float ay,float bx,float by,float radius)
        : x(ax), y(ay), dx(bx-ax), dy(by-ay), r2(radius*radius)
    {
        left = static_cast<int>(std::floor(std::min(ax,bx)-radius));
        top = static_cast<int>(std::floor(std::min(ay,by)-radius));
        width = static_cast<int>(std::ceil(std::max(ax,bx)+radius))-left+1;
        height = static_cast<int>(std::ceil(std::max(ay,by)+radius))-top+1;
        pixels.resize(static_cast<size_t>(width)*height);
    }

    void triangle(int mesh,const Point* points,const unsigned* indices)
    {
        const auto& a = points[indices[0]];
        const auto& b = points[indices[1]];
        const auto& c = points[indices[2]];
        if (a.z < 0 || b.z < 0 || c.z < 0) return;
        const float minX = std::max(float(left),std::min({a.x,b.x,c.x}));
        const float maxX = std::min(float(left+width-1),std::max({a.x,b.x,c.x}));
        const float minY = std::max(float(top),std::min({a.y,b.y,c.y}));
        const float maxY = std::min(float(top+height-1),std::max({a.y,b.y,c.y}));
        if (minX > maxX || minY > maxY) return;
        const float area = (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        if (std::abs(area) < 1e-7f) return;
        const float length2 = dx*dx+dy*dy;
        for (int py = int(std::ceil(minY)); py <= maxY; ++py)
        for (int px = int(std::ceil(minX)); px <= maxX; ++px)
        {
            const float u = ((px-a.x)*(c.y-a.y)-(py-a.y)*(c.x-a.x))/area;
            const float v = ((b.x-a.x)*(py-a.y)-(b.y-a.y)*(px-a.x))/area;
            const float w = 1-u-v;
            if (u < 0 || v < 0 || w < 0) continue;
            const float t = length2 > 0 ? std::clamp(((px-x)*dx+(py-y)*dy)/length2,0.f,1.f) : 0;
            const float sx = px-x-t*dx, sy = py-y-t*dy;
            if (sx*sx+sy*sy > r2) continue;
            auto& hit = pixels[(py-top)*width+px-left];
            const float z = a.z*w+b.z*u+c.z*v;
            if (z < hit.depth)
                hit = {mesh,indices[w >= u && w >= v ? 0 : u >= v ? 1 : 2],z};
        }
    }

    const std::vector<Hit>& hits() const { return pixels; }

private:
    float x,y,dx,dy,r2;
    int left,top,width,height;
    std::vector<Hit> pixels;
};
