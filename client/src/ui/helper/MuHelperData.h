#pragma once

#include <array>
#include <string>

namespace MUHelper
{
    constexpr int MaxHelperRange = 15;
    int TripleShotConeAngle(int sx, int sy, int tx, int ty);

    // Ported from 97k2027 (adapted from Main5.2/MuHelper/MuHelperData.h).
    // Skill IDs are native 0.97k skill indices.
    struct ConfigData
    {
        int iHuntingRange = 6;
        bool bReturnToOriginalPosition = true;
        int iMaxSecondsAway = 10;
        std::array<int, 3> aiSkill = {{0, 0, 0}};
        std::array<int, 3> aiSkillInterval = {{0, 5, 10}};
        std::array<int, 3> aiSkillMobs = {{0, 0, 0}};
        std::array<int, 3> aiSkillPreCon = {{0, 0, 0}}; // 0: Within hunting range, 1: Attacking me
        bool bUseCombo = false;
        std::array<int, 3> aiBuff = {{0, 0, 0}};
        int iBuffCastInterval = 60;
        bool bSupportParty = false;
        bool bAutoAcceptParty = false;
        bool bAutoAcceptGuild = false;
        bool bAutoHeal = false;
        int iHealThreshold = 50;
        bool bUseHealPotion = true;
        int iPotionThreshold = 50;
        bool bUseManaPotion = true;
        bool bPreferLargeMana = false;
        int iManaThreshold = 30;
        bool bRepairItem = false;
        int iObtainingRange = 3;
        bool bPickAllItems = false;
        bool bPickSelectItems = true;
        bool bPickJewel = true;
        bool bPickZen = true;
        bool bPickExcellent = false;
        bool bPickExtraItems = false;
        bool bStackPickup = true;
        // Semicolon-separated item-name fragments, maximum 120 bytes.
        std::string extraItems;

        void Normalize();
    };

    bool IsBuffSkill(int skill);
    bool IsAttackSkill(int skill);
    bool MatchesItem(const ConfigData& config, int type, int excellent,
        const std::string& name);
}
