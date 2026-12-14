#pragma once
#include <deque>
#include <utility>

// A continuous drag or a single text edit occupies one undo slot.
template<class T>
class EditHistory
{
    struct Entry { T value; unsigned long long revision; };
    std::deque<Entry> past, future;
    unsigned long long current = 0, saved = 0, serial = 0;
    bool grouping = false;

public:
    bool canUndo() const { return !past.empty(); }
    bool canRedo() const { return !future.empty(); }
    unsigned long long revision() const { return current; }
    bool changed() const { return current != saved; }
    void markSaved() { saved = current; grouping = false; }
    void reset(bool dirty = false)
    {
        past.clear(); future.clear();
        saved = current = 0;
        if (dirty) current = ++serial;
        grouping = false;
    }
    void finish() { grouping = false; }
    void record(T previous, bool continuous)
    {
        if (!grouping)
        {
            if (past.size() >= 64) past.pop_front();
            past.push_back({ std::move(previous), current });
        }
        grouping = continuous;
        current = ++serial;
        future.clear();
    }
    bool step(T& value, bool redo)
    {
        auto& from = redo ? future : past;
        auto& to = redo ? past : future;
        if (from.empty()) return false;
        to.push_back({ std::move(value), current });
        value = std::move(from.back().value);
        current = from.back().revision;
        from.pop_back();
        grouping = false;
        return true;
    }
};
