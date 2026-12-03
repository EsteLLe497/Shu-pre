#include "ai/profile/HeroineProfile.h"
#include <winrt/base.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace
{
    int checks = 0;
    void check(bool ok, const char* message) { ++checks; if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
    void write(const std::filesystem::path& path, const std::string& text) { std::ofstream file(path, std::ios::binary); file << text; }
}

int main()
{
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    using namespace AI;
    for (const auto& id : { "norika", "original" })
    {
        HeroineProfile profile; std::string error;
        check(HeroineProfiles::load(id, profile, error), "shipped profile loads");
        ProfilePrompt prompt;
        check(profile.prompt(u8"こんにちは", HeroineProfiles::promptBudget(4096), prompt, error) && !prompt.text.empty(), "shipped core fits default context");
    }
    const auto ids = HeroineProfiles::list();
    check(std::find(ids.begin(), ids.end(), "_template") == ids.end(), "template is never an active character");
    check(!HeroineProfiles::validId("../outside") && !HeroineProfiles::validId("a/b") && !HeroineProfiles::validId("_template"), "profile identifiers cannot escape the root");
    const auto root = std::filesystem::path(".codex-build") / ("profile-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root / "a"); std::filesystem::create_directory(root / "b");
    const std::string profileA = R"({"version":1,"id":"a","display_name":"A","model_files":["A.fbx"],"core":{"identity":"Core A"},"sections":[{"id":"food","title":"Food","keywords":["FOOD"],"text":"likes apples","priority":10},{"id":"school","title":"School","keywords":["school"],"text":"studies art","priority":90},{"id":"secret","title":"Secret","text":"LOCKED_SPOILER","priority":100,"enabled":false}]})";
    const std::string profileB = R"({"version":1,"id":"b","display_name":"B","model_files":["B.fbx"],"core":{"identity":"Core B"},"sections":[]})";
    write(root / "a/profile.json", profileA); write(root / "b/profile.json", profileB);
    write(root / "a/player.local.json", R"({"version":1,"player_name":"Tanaka","preferred_address":"Senpai","relationship":"friends","facts":[{"id":"promise","title":"Promise","keywords":["station"],"text":"meet at station"}]})");
    write(root / "b/player.local.json", R"({"version":1,"player_name":"Ozawa","preferred_address":"Ozawa","relationship":"strangers","facts":[]})");
    HeroineProfile a, b; std::string error;
    check(HeroineProfiles::load("a", a, error, root.string()) && a.hasPlayerFile, "local personalization loads");
    check(HeroineProfiles::load("b", b, error, root.string()), "second heroine loads independently");
    check(a.matchesModel("asset/model/a.FBX") && !a.matchesModel("B.fbx"), "model mapping ignores ASCII case and directories");
    ProfilePrompt prompt;
    check(a.prompt("food", 1000, prompt, error), "prompt composed");
    check(prompt.text.find("Core A") != std::string::npos && prompt.text.find("Tanaka") != std::string::npos, "identity and player core always included");
    check(prompt.text.find("LOCKED_SPOILER") == std::string::npos, "disabled secrets never sent even with spare budget");
    check(!prompt.selected.empty() && prompt.selected[0] == "food", "question keywords outrank unrelated priorities");
    check(a.prompt("station", 1000, prompt, error) && prompt.selected[0] == "player/promise", "personal facts retrieved by question");
    check(b.prompt("food", 1000, prompt, error) && prompt.text.find("Tanaka") == std::string::npos && prompt.text.find("Core A") == std::string::npos, "heroine and player information do not cross profiles");
    a.sections[0].text.assign(10000, 'x');
    check(a.prompt("food", 400, prompt, error) && prompt.text.size() <= 400 && prompt.omitted > 0, "oversized blocks omitted without truncating UTF8");
    const auto oldPrompt = prompt.text;
    check(!a.prompt("food", 10, prompt, error) && prompt.text == oldPrompt, "core budget failure is atomic");
    check(HeroineProfiles::promptBudget(2048) < HeroineProfiles::promptBudget(4096)
        && HeroineProfiles::promptBudget(8192) <= 14000, "context budget bounded");
    write(root / "b/profile.json", "invalid json");
    check(!HeroineProfiles::load("b", a, error, root.string()) && a.id == "a", "invalid JSON preserves previous profile");
    write(root / "b/profile.json", profileB);
    write(root / "b/player.local.json", "{}");
    check(!HeroineProfiles::load("b", b, error, root.string()) && b.id == "b", "malformed personalization rejected atomically");
    write(root / "b/player.local.json", R"({"version":1})");
    write(root / "b/profile.json", std::string("\xc0\xaf", 2));
    check(!HeroineProfiles::load("b", b, error, root.string()), "invalid UTF8 rejected");
    for (const auto& id : { "a", "b" })
    {
        std::filesystem::remove(root / id / "profile.json");
        std::filesystem::remove(root / id / "player.local.json");
        std::filesystem::remove(root / id);
    }
    std::filesystem::remove(root);
    std::cout << checks << " profile checks passed\n";
    winrt::uninit_apartment();
}
