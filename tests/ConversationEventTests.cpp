#include "../Dialogue/ConversationEvent.h"
#include <winrt/base.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>

namespace
{
    int checks = 0;
    void check(bool ok, const char* message) { ++checks; if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
}

int main()
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    using namespace Dialogue;
    std::string error;
    const auto events = loadEvents("asset/ai/heroines/norika/dialogues", error);
    check(error.empty() && events.size() == 2, "sample events load and validate");
    check(events[0].id == "reunion", "events ordered by priority");
    const auto reunion = events[0], invitation = events[1];
    Progress p; EventPlayer player;
    check(!player.blocked(invitation, p, 100).empty(), "prerequisite completion blocks event");
    check(player.start(reunion, p, 100), "first talk starts");
    check(p.events[reunion.id].started == 1 && p.events[reunion.id].completed == 0, "start and completion recorded separately");
    check(!player.start(invitation, p, 101), "active conversation excludes another event");
    check(!player.advance(p, 101) && !player.advance(p, 101, 6), "choice node rejects missing/out of range selection");
    check(player.advance(p, 102, 0) && player.node()->id == "welcome", "choice leads to fixed reply");
    check(!p.flags.count("reunion_talk_now"), "choice effects not committed before completion");
    player.cancel();
    check(!player.active() && p.events[reunion.id].completed == 0 && !p.flags.count("reunion_talk_now"), "interruption preserves unfinished state and rolls back flags");
    check(player.start(reunion, p, 110), "interrupted once-only event can retry");
    check(player.advance(p, 111, 1) && player.advance(p, 112), "alternative branch completes");
    check(p.events[reunion.id].completed == 1 && p.flags["reunion_finished"] && !p.flags["reunion_talk_now"], "finish effects and selected flags committed");
    check(player.blocked(invitation, p, 113).empty(), "completion unlocks next event");
    check(!player.start(reunion, p, 113), "immediate revisit is rate limited");
    check(player.start(reunion, p, 130) && player.revisiting() && player.node()->text == reunion.revisit.text, "once-only event substitutes recent revisit line");
    check(player.advance(p, 131) && p.events[reunion.id].completed == 1, "revisit does not complete main event again");
    check(player.start(reunion, p, 500) && player.node()->text == reunion.revisitLater.text, "later revisit avoids stale just-now wording");
    check(player.advance(p, 501), "later revisit ends");
    const auto before = p;
    check(player.start(reunion, p, 502, true) && !player.revisiting(), "preview bypasses conditions and starts main script");
    check(player.advance(p, 503, 0) && player.advance(p, 504), "preview follows choices");
    check(p.events[reunion.id].started == before.events.at(reunion.id).started && p.flags == before.flags, "preview never mutates real records/flags");
    check(player.turns().size() == 2 && player.turns()[1].first == reunion.nodes[0].choices[0].text, "history includes only actual selected branch");
    auto once = reunion; once.revisit.text.clear(); once.revisitLater.text.clear();
    check(!player.start(once, p, 900), "once without revisit remains blocked");
    auto repeat = reunion; repeat.repeat = "cooldown"; repeat.cooldown = 60;
    check(!player.start(repeat, p, 520) && player.start(repeat, p, 561), "cooldown persists across revisit timestamps"); player.cancel();
    repeat.repeat = "always";
    check(!player.start(repeat, p, 561) && player.start(repeat, p, 563), "every-time has minimum one second debounce"); player.cancel();
    auto gated = invitation; gated.requiresFlags["gate"] = true;
    check(!player.blocked(gated, p, 1000).empty(), "required true flag blocks when absent"); p.flags["gate"] = true;
    check(player.blocked(gated, p, 1000).empty(), "required true flag unlocks"); gated.requiresFlags["gate"] = false;
    check(!player.blocked(gated, p, 1000).empty(), "required false flag checks existing true"); p.flags["gate"] = false;
    check(player.blocked(gated, p, 1000).empty(), "required false flag unlocks");
    auto bad = reunion; bad.nodes[0].choices[0].next = "missing";
    check(!validate(bad, error), "dangling choice rejected");
    bad = reunion; bad.nodes[1].next = "start";
    check(!validate(bad, error), "cycle rejected");
    bad = reunion; bad.nodes[1].id = "start";
    check(!validate(bad, error), "duplicate node ID rejected");
    bad = reunion; bad.id = "../escape";
    check(!validate(bad, error), "path traversal rejected");
    bad = reunion; bad.radius = std::numeric_limits<float>::quiet_NaN();
    check(!validate(bad, error), "nonfinite trigger rejected");
    bad = reunion; bad.nodes[1].text = std::string(241, 'a');
    check(!validate(bad, error), "240 character speech limit enforced");
    bad = reunion; bad.nodes[1].text.clear(); for (int i = 0; i < 240; ++i) bad.nodes[1].text += u8"あ";
    check(validate(bad, error), "Japanese limit counts characters instead of bytes");
    bad.nodes[1].text += u8"あ"; check(!validate(bad, error), "Japanese over limit rejected");
    bad = reunion; bad.nodes[0].next = "welcome";
    check(!validate(bad, error), "ambiguous choices plus next rejected");
    bad = reunion; bad.nodes[0].choices[0].next.clear();
    check(!validate(bad, error), "choice must have fixed reply destination");
    bad = reunion; bad.enabled = false;
    check(!player.start(bad, p, 1100), "disabled event never starts in production");
    check(player.start(bad, p, 1100, true), "disabled draft can preview"); player.cancel();
    const auto folder = std::filesystem::path(".codex-build") / ("event-tests-" + std::to_string(static_cast<long long>(now() * 1000000)));
    std::filesystem::create_directories(folder);
    const auto save = (folder / "progress.json").string();
    check(saveProgress(save, p, error), "progress atomically saved");
    Progress loaded;
    check(loadProgress(save, loaded, error) && loaded.events[reunion.id].completed == 1 && loaded.flags == p.flags, "restart restores completions and flags");
    EventPlayer restored;
    check(!restored.blocked(once, loaded, 1200).empty(), "restart preserves once-only exclusion");
    check(saveEvent(folder.string(), reunion, error), "event editor data saved");
    Event loadedEvent;
    check(loadEvent((folder / "reunion.json").string(), loadedEvent, error) && loadedEvent.nodes[0].choices[0].flags == reunion.nodes[0].choices[0].flags, "editor roundtrip preserves branch effects");
    { std::ofstream f(folder / "bad.json"); f << "{}"; }
    const auto list = loadEvents(folder.string(), error);
    check(list.size() == 1 && !error.empty(), "invalid event files reported without losing valid events");
    { std::ofstream f(save); f << "corrupt"; }
    check(!loadProgress(save, loaded, error) && loaded.events[reunion.id].completed == 1, "corrupt save does not replace known progress");
    check(!saveEvent(folder.string(), bad = Event{}, error), "invalid draft cannot overwrite files");
    player.resetRecord(p, reunion.id);
    check(!p.events.count(reunion.id) && p.flags.count("reunion_finished"), "record reset affects selected event only and preserves shared flags");
    check(player.start(reunion, p, 1200), "reset allows event replay");
    auto count = p.events.size(); player.resetRecord(p, reunion.id);
    check(p.events.size() == count, "reset disabled while event active"); player.cancel();
    std::filesystem::remove(folder / "progress.json"); std::filesystem::remove(folder / "reunion.json"); std::filesystem::remove(folder / "bad.json"); std::filesystem::remove(folder);
    std::cout << checks << " conversation event checks passed\n";
    winrt::uninit_apartment();
}
