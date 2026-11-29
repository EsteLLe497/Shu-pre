#pragma once
#include <string>
#include <vector>

namespace AI
{
    struct ProfileSection
    {
        std::string id, title, text;
        std::vector<std::string> keywords;
        int priority = 50;
        bool enabled = true;
    };

    struct ProfilePrompt
    {
        std::string text;
        std::vector<std::string> selected;
        size_t omitted = 0;
    };

    struct HeroineProfile
    {
        std::string id, displayName, core, playerCore;
        std::vector<std::string> modelFiles;
        std::vector<ProfileSection> sections, playerFacts;
        bool hasPlayerFile = false;
        bool matchesModel(const std::string& path) const;
        bool prompt(const std::string& question, size_t byteBudget, ProfilePrompt& output, std::string& error) const;
    };

    namespace HeroineProfiles
    {
        bool validId(const std::string& id);
        std::vector<std::string> list(const std::string& root = "asset/ai/heroines");
        bool load(const std::string& id, HeroineProfile& output, std::string& error, const std::string& root = "asset/ai/heroines");
        size_t promptBudget(unsigned int contextTokens);
    }
}
