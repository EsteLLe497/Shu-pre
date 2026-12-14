#pragma once

// 連続ドラッグ中は書き込みをまとめる。長い操作中も最大15秒で一度保存する。
class PreviewBackup
{
    unsigned long long observed = 0;
    bool started = false;
    double first = -1, last = 0, retry = 0;

public:
    bool tracking() const { return started; }

    bool due(unsigned long long revision, double now)
    {
        if (!started || revision != observed)
        {
            started = true;
            observed = revision;
            if (first < 0)
                first = now;
            last = now;
        }
        return first >= 0 && now >= retry && (now - last >= 2 || now - first >= 15);
    }

    void completed(bool success, double now)
    {
        if (success)
        {
            first = -1;
            retry = 0;
        }
        else
        {
            if (first < 0)
                first = now;
            retry = now + 5;
        }
    }
};
