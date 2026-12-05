#include "stdafx.h"
#include "ui/helper/MuHelperData.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace MUHelper
{
    namespace
    {
        int Bound(int value, int low, int high)
        {
            return value < low ? low : (value > high ? high : value);
        }

        std::string Lower(std::string text)
        {
            for (size_t i = 0; i < text.size(); ++i)
                text[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
            return text;
        }
    }

    int TripleShotConeAngle(int sx, int sy, int tx, int ty)
    {
        if (sx == tx && sy == ty) return -1;
        double degrees = std::atan2(static_cast<double>(ty - sy), static_cast<double>(tx - sx)) *
            180.0 / 3.14159265358979323846 - 90.0;
        if (degrees < 0) degrees += 360.0;
        return static_cast<int>(std::floor(degrees * 255.0 / 360.0 + .5));
    }

    bool IsBuffSkill(int skill)
    {
        return skill == 16 || skill == 27 || skill == 28 || skill == 48;
    }

    bool IsAttackSkill(int skill)
    {
        return (skill >= 1 && skill <= 14 && skill != 6) || skill == 17 ||
            (skill >= 19 && skill <= 24) || skill == 41 || skill == 42 ||
            skill == 43 || skill == 47 || skill == 49 || skill == 51 ||
            skill == 52 || skill == 54 || skill == 55 || skill == 56;
    }

    void ConfigData::Normalize()
    {
        iHuntingRange = Bound(iHuntingRange, 1, MaxHelperRange);
        iObtainingRange = Bound(iObtainingRange, 1, MaxHelperRange);
        iMaxSecondsAway = Bound(iMaxSecondsAway, 1, 60);
        iBuffCastInterval = Bound(iBuffCastInterval, 10, 600);
        iHealThreshold = Bound(iHealThreshold, 10, 90);
        iPotionThreshold = Bound(iPotionThreshold, 10, 90);
        iManaThreshold = Bound(iManaThreshold, 10, 90);
        for (int i = 0; i < 3; ++i)
        {
            if (!IsAttackSkill(aiSkill[i])) aiSkill[i] = 0;
            if (!IsBuffSkill(aiBuff[i])) aiBuff[i] = 0;
            for (int prev = 0; prev < i; ++prev)
            {
                if (aiSkill[i] && aiSkill[i] == aiSkill[prev]) aiSkill[i] = 0;
                if (aiBuff[i] && aiBuff[i] == aiBuff[prev]) aiBuff[i] = 0;
            }
            aiSkillInterval[i] = Bound(aiSkillInterval[i], 0, 120);
            aiSkillMobs[i] = Bound(aiSkillMobs[i], 0, 6);
            aiSkillPreCon[i] = Bound(aiSkillPreCon[i], 0, 1);
        }
        if (extraItems.size() > 120) extraItems.resize(120);
    }

    bool MatchesItem(const ConfigData& config, int type, int excellent,
        const std::string& name)
    {
        if (type < 0 || type >= 16 * 32) return false;
        if (config.bPickAllItems) return true;
        if (!config.bPickSelectItems) return false;
        // 0.97 item numbering uses 32 items per section.
        if (config.bPickZen && type == 14 * 32 + 15) return true;
        if (config.bPickJewel && (type == 12 * 32 + 15 ||
            type == 14 * 32 + 13 || type == 14 * 32 + 14 ||
            type == 14 * 32 + 16 || type == 14 * 32 + 22)) return true;
        if (config.bPickExcellent && (excellent & 0x3F)) return true;
        const auto matchesNames = [&](const std::string& names) -> bool
        {
            const std::string lowerName = Lower(name);
            size_t begin = 0;
            while (begin < names.size())
            {
                size_t end = names.find(';', begin);
                if (end == std::string::npos) end = names.size();
                const std::string part = names.substr(begin, end - begin);
                const size_t first = part.find_first_not_of(" \t"), last = part.find_last_not_of(" \t");
                if (first != std::string::npos && lowerName.find(Lower(part.substr(first, last - first + 1))) != std::string::npos) return true;
                begin = end + 1;
            }
            return false;
        };
        return config.bPickExtraItems && matchesNames(config.extraItems);
    }
}
