#pragma once
#include "graphics/animation/ClipSequence.h"

// 選択順の末尾をドラッグとインスペクターの基準にする。
class ClipSelection
{
    std::vector<int> indices;

  public:
    const std::vector<int>& items() const
    {
        return indices;
    }
    bool empty() const
    {
        return indices.empty();
    }
    int primary() const
    {
        return empty() ? -1 : indices.back();
    }
    bool contains(int index) const
    {
        return std::find(indices.begin(), indices.end(), index) != indices.end();
    }
    void clear()
    {
        indices.clear();
    }

    void select(int index, bool extend = false)
    {
        if (!extend)
            clear();
        if (index < 0)
            return;
        const auto found = std::find(indices.begin(), indices.end(), index);
        if (found != indices.end())
            indices.erase(found);
        indices.push_back(index);
    }

    void toggle(int index)
    {
        const auto found = std::find(indices.begin(), indices.end(), index);
        if (found == indices.end())
            select(index, true);
        else
            indices.erase(found);
    }

    void range(const Sequence::List& clips, float a, float b)
    {
        clear();
        if (a == b)
            return;
        for (int i = 0; i < static_cast<int>(clips.size()); ++i)
            if (clips[i].start < std::max(a, b) && clips[i].end() > std::min(a, b))
                indices.push_back(i);
    }

    float start(const Sequence::List& clips) const
    {
        float value = Sequence::limit;
        for (int i : indices)
            value = std::min(value, clips[i].start);
        return value;
    }

    float end(const Sequence::List& clips) const
    {
        float value = 0;
        for (int i : indices)
            value = std::max(value, clips[i].end());
        return value;
    }

    // 一括移動では共通の移動量を制限し、クリップ間の同期を保つ。
    Sequence::List move(const Sequence::List& original, float delta) const
    {
        auto result = original;
        delta = std::max(-start(original), std::min(delta, Sequence::limit - end(original)));
        for (int i : indices)
            result[i].start += delta;
        return result;
    }

    // 元の配置が変わっても貼り付けられるように、先頭からの相対時間で保持する。
    Sequence::List copy(const Sequence::List& clips) const
    {
        Sequence::List result;
        const float origin = start(clips);
        for (int i : indices)
        {
            result.push_back(clips[i]);
            result.back().start -= origin;
        }
        return result;
    }

    // 呼び出し側で配置全体を検証してから確定する。
    static ClipSelection paste(Sequence::List& destination, const Sequence::List& contents, float time)
    {
        ClipSelection added;
        for (const auto& clip : contents)
        {
            added.indices.push_back(static_cast<int>(destination.size()));
            destination.push_back(clip);
            destination.back().start += time;
        }
        return added;
    }

    // 複製は対象の段の末尾に貼り付ける。コピー済みの内容は変更しない。
    ClipSelection duplicate(Sequence::List& clips) const
    {
        bool motion = false, voice = false;
        for (int i : indices)
        {
            if (clips[i].voice)
                voice = true;
            else
                motion = true;
        }
        float tail = 0;
        for (const auto& clip : clips)
            if (clip.voice ? voice : motion)
                tail = std::max(tail, clip.end());
        return paste(clips, copy(clips), tail);
    }

    // 検証前のコピーを編集し、分割後の右側を選択する。未選択なら全段を対象にする。
    ClipSelection split(Sequence::List& clips, float time) const
    {
        ClipSelection rightParts;
        const int count = static_cast<int>(clips.size());
        for (int i = 0; i < count; ++i)
        {
            if (!empty() && !contains(i))
                continue;
            auto& left = clips[i];
            if (time <= left.start || time >= left.end())
                continue;

            auto right = left;
            left.length = time - left.start;
            right.start = left.end();
            right.offset += left.length;
            right.length -= left.length;
            rightParts.indices.push_back(static_cast<int>(clips.size()));
            clips.push_back(right);
        }
        return rightParts;
    }

    void erase(Sequence::List& clips)
    {
        std::sort(indices.begin(), indices.end());
        for (auto it = indices.rbegin(); it != indices.rend(); ++it)
            clips.erase(clips.begin() + *it);
        clear();
    }
};
