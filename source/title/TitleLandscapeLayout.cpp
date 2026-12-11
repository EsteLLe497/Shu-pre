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
            "asset/maps/rural-town/oak.glb",
            "asset/maps/rural-town/valley-bamboo-a.obj",
            "asset/maps/rural-town/village-house-light.obj",
            "asset/maps/rural-town/village-house-dark.obj",
            "asset/maps/rural-town/farm-tool-shed.obj",
            "asset/maps/rural-town/farm-crates.obj",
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
                for (int clump = 0; clump < 6; ++clump)
                    placements.push_back({ ModelKind::grass, { side * 5.5f, groundHeight, z + clump * 5 - 13 },
                        1.4f + 0.1f * (clump % 3), row * 0.4f });
                placements.push_back({ ModelKind::pole, { side * 7.5f, groundHeight, z + 8 }, 7, 0 });
                placements.push_back({ ModelKind::fence, { side * 9.5f, groundHeight, z }, 4.2f, 1.5707963f });
                const float variation = static_cast<float>((row * 7) % 5);
                if (row % 4 != 2)
                    placements.push_back({ row % 2 ? ModelKind::houseLight : ModelKind::houseDark,
                        { side * (112 + variation * 9), groundHeight, z + 7 + variation },
                        8 + variation * 0.56f, side * 1.5707963f + (variation - 2) * 0.17f });
                if (row % 3 == 0)
                {
                    placements.push_back({ ModelKind::shed, { side * 91, groundHeight, z - 7 }, 8, 0 });
                    placements.push_back({ ModelKind::crates, { side * 86, groundHeight, z - 4 }, 1.55f, row * 0.31f });
                }
                for (int tree = 0; tree < 3; ++tree)
                    placements.push_back({ ModelKind::tree,
                        { side * (125 + tree * 16 + variation * 2), groundHeight, z + tree * 9 - 12 + variation },
                        12 + variation + tree, row * 0.71f + tree * 1.17f });
                // 田を遮りすぎないよう、集落の背後と畦道の端に木をまとめる。
                const int grove = (row + (side > 0 ? 2 : 0)) % 4;
                if (grove != 2)
                    placements.push_back({ ModelKind::oak,
                        { side * (89 + variation * 2.7f), groundHeight, z + 12 - variation },
                        7.0f + variation * 0.85f, row * 1.29f });
                if (grove == 0 || grove == 3)
                    placements.push_back({ ModelKind::tree,
                        { side * (131 + variation * 4.5f), groundHeight, z - 3 },
                        9 + variation, row * 1.07f });
                if (grove == 1)
                {
                    placements.push_back({ ModelKind::bamboo,
                        { side * (81.6f + variation * 0.4f), groundHeight, z + 4 },
                        5.0f + variation * 0.35f, row * 0.54f });
                    placements.push_back({ ModelKind::oak,
                        { side * (9.0f + variation), groundHeight, z - 8 }, 4.7f + variation * 0.48f, row * 0.91f });
                }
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
