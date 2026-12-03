#pragma once
class HeroineConversation;
namespace Dialogue
{
namespace EventPanel
{
    bool isOpen();
    void open();
    void close();
    void drawLauncher(HeroineConversation& conversation);
    void drawEditor(HeroineConversation& conversation);
    void drawPlayback(HeroineConversation& conversation);
}
}
