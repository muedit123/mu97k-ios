#pragma once

#include "ui/helper/MuHelperData.h"
#include "ui/helper/HelperStackProtocol.h"
#include "platform/PlatformHeaders.h"
#include <cstddef>
#include <string>
#include <vector>

namespace MUHelper
{
    class CMuHelper
    {
    public:
        CMuHelper();
        void Init();
        void Toggle();
        void Stop();
        void ResetSession();
        void UpdateState();
        void ItemGetResult(BYTE result);
        bool AutoAcceptRequest(BYTE head, const BYTE* packet, int size);
        bool ReceiveStackCapability(const BYTE* packet, size_t size);
        void SendPickupOptions() const;
        bool HasPickupServer() const { return m_pickServerReady; }
        bool IsActive() const { return m_active; }
        void Load();
        bool Save();
        bool SaveConfig(const ConfigData& config);
        ConfigData& GetConfig() { return m_config; }
        int FindSkillSlot(int skill) const;
        int GetSkillHotkey(int skill) const;
        std::string ItemDisplayName(int type, int level) const;
        int GetTripleShotConeAngle(int sx, int sy, int fallback) const;
        int GetPowerSlashConeAngle(int sx, int sy, int fallback) const;
        std::vector<int> GetSkills(bool buffs) const;
        DWORD ElapsedSeconds() const;
        static void SkillProc(void* character);

    private:
        static constexpr int kMaxViewport = 400;

        bool Ready() const;
        bool Work(DWORD now);
        bool Cast(int skill, int target);
        bool SeparateTripleShotTarget(int target);
        bool RecoverHealth(DWORD now);
        bool Buff(DWORD now);
        bool ObtainItem(DWORD now);
        bool MoveTo(int x, int y, float distance, bool chase = false);
        void ClearMovePath();
        bool BuildSmoothPath(int startX, int startY, int destX, int destY, float distance, bool chase);
        void TickSmoothMove(DWORD now);
        void RepairEquipments(DWORD now);
        int GetNearestTarget(int& count, int& attackingCount, DWORD now) const;
        bool EnsureCharacter();

        ConfigData m_config;
        bool m_active;
        bool m_paused;
        char m_name[11];
        std::string m_section;
        int m_world;
        int m_origX, m_origY;
        DWORD m_started, m_tick, m_away, m_potion, m_mana, m_heal, m_repair;
        DWORD m_skillTick[3], m_buffTick[3][6];
        int m_combo;
        int m_savedSkill;
        int m_selected;
        int m_item;
        DWORD m_itemSince;
        DWORD m_itemRetry[1000];
        DWORD m_itemIdentity;
        DWORD m_itemRetryIdentity[1000];
        int m_itemProgressX, m_itemProgressY;
        DWORD m_lastPick;
        bool m_pickPending;
        int m_pickFailures;
        int m_target;
        WORD m_targetKey;
        DWORD m_chaseTick;
        int m_chaseSkill;
        float m_chaseReach;
        bool m_separateActive;
        DWORD m_separateTick;
        int m_separateTries;
        int m_chasePosX, m_chasePosY;
        bool m_routeFailed;
        DWORD m_routeTick;
        bool m_routeValid;
        DWORD m_ignoredTargets[kMaxViewport];
        WORD m_ignoredKeys[kMaxViewport];
        DWORD m_supportTick;
        WORD m_buffKeys[3][6];
        bool m_pickServerReady;

        struct MoveTile { int x; int y; };
        std::vector<MoveTile> m_movePath;
        int m_moveDestX;
        int m_moveDestY;
        float m_moveDestDist;
        bool m_moveDestChase;
        size_t m_moveStepIdx;
        DWORD m_lastMoveCmdTick;
    };

    extern CMuHelper g_MuHelper;
}
