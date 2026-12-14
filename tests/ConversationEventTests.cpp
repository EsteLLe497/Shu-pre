#include "ai/events/ConversationEvent.h"
#include "editor/EditHistory.h"
#include "ai/events/TimelineEdit.h"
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
    TimelineEdit editor;
    Node track;
    track.keys = { {100, Track::emotion, 1}, {300, Track::gaze, 2},
        {460, Track::gesture, 1}, {1300, Track::emotion, 3} };
    const auto initial = encodeKeys(track);
    editor.selected = { {100,Track::emotion}, {300,Track::gaze}, {460,Track::gesture} };
    check(editor.constrain(-120, 1800) == -100 && editor.constrain(1450,1800) == 1340, "move clamps as a group");
    check(!editor.move(track,1200,1800) && encodeKeys(track)==initial, "collision cancels whole move");
    check(!editor.move(track,1500,1800) && encodeKeys(track)==initial, "out of range cannot commit");
    editor.snap = 3;
    check(editor.snapped(41,track,1,true)==42 && editor.snapped(1000,track,1,true)==1000, "24 fps uses absolute frame time");
    editor.snap = 5;
    check(editor.snapped(33,track,1,true)==33 && editor.snapped(999,track,1,true)==1000, "60 fps avoids cumulative rounding");
    editor.snap = 6;
    check(editor.snapped(1305,track,1,true)==1300 && editor.snapped(102,track,1,true)==102, "snap excludes moving set");
    check(editor.snapped(1305,track,2,true)==1305, "key snap tolerance is in pixels");
    editor.snap = 2;
    check(editor.snapped(357,track,1,true)==400, "100ms snap");
    EditHistory<Node> moves;
    Node old = track;
    check(editor.move(track,300,1800) && track.keys[0].ms==400 && track.keys[1].ms==600
        && track.keys[2].ms==760 && track.keys[3].ms==1300, "group offsets preserved");
    moves.record(old,false);
    check(moves.step(track,false) && encodeKeys(track)==initial && !moves.canUndo(), "single undo for group move");
    check(moves.step(track,true) && editor.erase(track) && track.keys.size()==1 && track.keys[0].ms==1300, "group delete after redo");
    editor.magnify(4,0.75f);
    check(editor.left==0.5625f && editor.left+0.75f/editor.zoom==0.75f, "zoom keeps cursor anchored");
    editor.pan(2);
    check(editor.left==0.75f, "pan clamps to end");
    editor.magnify(0.01f,0.5f);
    check(editor.zoom==1 && editor.left==0, "zoom out fits full clip");
    EditHistory<Event> history;
    auto edit = reunion;
    history.record(edit, true);
    setKey(edit.nodes.front(), {100, Track::gaze, 1});
    history.record(edit, true);
    setKey(edit.nodes.front(), {200, Track::gesture, 2});
    history.finish();
    check(history.step(edit, false) && edit.nodes.front().keys.empty() && !history.canUndo()
        && !history.changed(), "drag is one undo step");
    check(history.step(edit, true) && edit.nodes.front().keys.size() == 2 && history.changed(), "redo restores keys");
    history.markSaved();
    check(history.step(edit, false) && history.changed(), "undo past saved revision");
    check(history.step(edit, true) && !history.changed(), "return to saved revision");
    history.step(edit, false);
    history.record(edit, false);
    edit.title = "other";
    check(!history.canRedo() && history.changed(), "new branch discards redo");
    history.reset(true);
    check(!history.canUndo() && !history.canRedo() && history.changed(), "new document boundary");
    EditHistory<int> bounded;
    for (int i = 0; i < 100; ++i) bounded.record(i, false);
    int cursor = 100;
    for (int i = 0; i < 64; ++i) bounded.step(cursor, false);
    check(cursor == 36 && !bounded.canUndo(), "history retains last 64 edits");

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
    auto voiced = reunion;
    voiced.nodes[0].voice = u8"再会 01.wav";
    voiced.revisit.voice = "again.wav";
    auto& line = voiced.nodes[0];
    check(setKey(line, {1250, Track::gesture, 2}) && setKey(line, {450, Track::gaze, 2})
        && setKey(line, {450, Track::emotion, 1}), "independent sorted tracks");
    check(sample(line,449).emotion == line.emotion && sample(line,449).gaze == Gaze::player, "initial values");
    check(sample(line,450).emotion == HeroineEmotion::happy && sample(line,450).gaze == Gaze::left, "simultaneous keys");
    check(sample(line,1250).gestureMs == 1250 && sample(line,1260).gesture == HeroineGestureKind::tilt
        && sample(line,1249).gestureMs == -1, "one-shot timestamp and backwards seek");
    check(setKey(line, {450, Track::gaze, 3}) && line.keys.size() == 3 && sample(line,1500).gaze == Gaze::right, "replace same track only");
    check(!setKey(line, {-1,Track::gesture,2}) && !setKey(line,{0,Track::emotion,5}) && !setKey(line,{180001,Track::gaze,0}), "invalid keys");
    check(setKey(voiced.revisit, {0,Track::gesture,1}), "revisit key at start");
    Node copy;
    copy.text = "keep";
    const auto legacy = encodeKeys(line);
    check(legacy.find("GM31K1_") == 0, "unmodified nodes retain K1");
    line.layers.motion = "Running Jump";
    line.layers.mask = Mask::leftArm;
    line.layers.additive = true;
    auto& upper = line.layers.tracks[0];
    upper.percent = 80;
    upper.fadeIn = 200;
    upper.fadeOut = 200;
    upper.keys = {{0, 0}, {1000, 100}};
    auto& faceLayer = line.layers.tracks[static_cast<int>(Layer::face)];
    faceLayer.solo = true;
    check(line.layers.sample(500, 1300).upper == 0, "solo isolates face");
    faceLayer.mute = true;
    check(line.layers.sample(500, 1300).face == 0, "mute overrides solo");
    faceLayer.solo = false;
    const auto half = line.layers.sample(500, 1300);
    check(half.upper > 0.399f && half.upper < 0.401f && half.face == 0, "curve times weight");
    check(line.layers.sample(1300, 1300).upper == 0 && line.layers.sample(0, 1300).upper == 0, "fade ends");
    check(line.layers.sample(500, 1300).upper == half.upper, "seeking is stateless");
    check(decodeKeys(encodeKeys(line),copy) && decodeKeys(legacy,copy) && !copy.layers.customized(), "K1 clears stale layers");
    check(!decodeKeys("GM31K2_0_0_1_47",copy) && encodeKeys(copy)==legacy, "invalid layer paste is atomic");
    bad = voiced;
    bad.nodes[0].layers.motion = "../Idle";
    check(!validate(bad,error), "motion names cannot escape library");
    bad = voiced;
    bad.nodes[0].layers.tracks[0].keys.push_back({1000, 50});
    check(!validate(bad,error), "duplicate layer key rejected");
    check(decodeKeys(encodeKeys(line),copy) && encodeKeys(copy)==encodeKeys(line) && copy.text=="keep", "preview exchange preserves dialogue");
    check(!decodeKeys("GM31K1_0_0_1_1_2_1_1_3",copy) && !decodeKeys("GM31K1_0_0_3",copy)
        && !decodeKeys("bad",copy) && encodeKeys(copy)==encodeKeys(line), "invalid paste is atomic");
    bad = voiced; bad.nodes[0].keys.push_back(line.keys[0]);
    check(!validate(bad,error), "unordered duplicate blocked");
    bad = voiced; bad.nodes[0].voice = "../other.wav";
    check(!validate(bad, error), "voice cannot escape library");
    bad = voiced; bad.nodes[0].voice = "C:\\folder\\file.wav";
    check(!validate(bad, error), "absolute paths rejected");
    check(saveEvent(folder.string(), voiced, error), "event editor data saved");
    Event loadedEvent;
    check(loadEvent((folder / "reunion.json").string(), loadedEvent, error) && loadedEvent.nodes[0].choices[0].flags == reunion.nodes[0].choices[0].flags, "editor roundtrip preserves branch effects");
    check(encodeKeys(loadedEvent.nodes[0])==encodeKeys(line) && encodeKeys(loadedEvent.revisit)==encodeKeys(voiced.revisit), "timeline JSON roundtrip");
    check(loadedEvent.nodes[0].voice == voiced.nodes[0].voice && loadedEvent.revisit.voice == voiced.revisit.voice, "node and revisit WAV roundtrip");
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
