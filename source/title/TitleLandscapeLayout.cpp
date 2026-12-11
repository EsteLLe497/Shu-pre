// =========================================================
// ファイルの情報[TitleLandscapeLayout.cpp]
// 制作者:Masatora Tanaka        日付：2026/12/03
// =========================================================
#include "title/TitleLandscapeLayout.h"
#include <cmath>

namespace TitleLandscapeLayout
{
    // 本編と同じアセットを共有し、車窓専用の複製ファイルを作らない。
    const char* modelPath(ModelKind kind)
    {
        static const char* const paths[] = {
            "asset/maps/rural-town/young-rice-rows.obj",
            "asset/maps/rural-town/roadside-grasses.obj",
            "asset/maps/rural-town/natural-beech.glb",
            "asset/maps/rural-town/village-house-light.obj",
            "asset/maps/rural-town/village-house-dark.obj",
            "asset/maps/rural-town/farm-tool-shed.obj",
            "asset/maps/rural-town/utility-pole.obj",
            "asset/maps/rural-town/field-fence.obj",
            "asset/maps/rural-town/valley-mountain-ring.glb"
        };
        static_assert(sizeof(paths) / sizeof(paths[0]) == static_cast<size_t>(ModelKind::count));
        const auto index = static_cast<size_t>(kind);
        return index < static_cast<size_t>(ModelKind::count) ? paths[index] : "";
    }

    // =========================================================
    // 1区間だけを配置。両側の窓を使え、繰り返し境界は視界外へ送る
    // =========================================================
    std::vector<Placement> makePlacements()
    {
        std::vector<Placement> placements;
        placements.reserve(704);
        for (float side : { -1.0f, 1.0f })
        {
            for (int row = 0; row < 16; ++row)
            {
                const float z = -240.0f + row * 32.0f;
                for (float x : { 18.0f, 42.0f, 68.0f })
                {
                    placements.push_back({ ModelKind::rice, { side * x, groundHeight, z }, 24, 0 });
                    placements.push_back({ ModelKind::rice, { side * x, groundHeight, z + 16 }, 24, 0 });
                }
                // 草・電柱は近景に置き、同じ移動速度でも大きく流れて見せる。
                for (int clump = 0; clump < 8; ++clump)
                    placements.push_back({ ModelKind::grass, { side * 5.5f, groundHeight, z + clump * 4 - 14 },
                        1.4f + 0.1f * (clump % 3), row * 0.4f });
                placements.push_back({ ModelKind::pole, { side * 7.5f, groundHeight, z + 8 }, 7, 0 });
                placements.push_back({ ModelKind::fence, { side * 9.5f, groundHeight, z }, 4.2f, 1.5707963f });
                const float variation = static_cast<float>((row * 7) % 5);
                if (row % 4 != 2)
                    placements.push_back({ row % 2 ? ModelKind::houseLight : ModelKind::houseDark,
                        { side * (112 + variation * 9), groundHeight, z + 7 + variation },
                        8 + variation * 0.56f, side * 1.5707963f + (variation - 2) * 0.17f });
                if (row % 3 == 0)
                    placements.push_back({ ModelKind::shed, { side * 58, groundHeight, z - 7 }, 8, 0 });
                for (int tree = 0; tree < 3; ++tree)
                    placements.push_back({ ModelKind::tree,
                        { side * (125 + tree * 16 + variation), groundHeight, z + tree * 9 - 12 },
                        13 + variation + tree, row * 0.71f });
            }
        }
        return placements;
    }

    // 倍精度で距離を保持し、長時間放置しても座標と速度の精度を落とさない。
    double advanceTravel(double travel, float speed, float seconds)
    {
        if (!std::isfinite(travel) || !std::isfinite(speed) || !std::isfinite(seconds)) return 0;
        if (seconds <= 0) return travel;
        const double next = std::fmod(travel + static_cast<double>(speed) * seconds, loopLength);
        return next < 0 ? next + loopLength : next;
    }
}
