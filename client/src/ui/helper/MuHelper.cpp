#include "stdafx.h"
#include "ui/helper/MuHelper.h"
#include "ui/helper/NewUIMuHelper.h"
#include "ui/helper/MuHelperUIState.h"
#include "game/core/HeroVitals.h"
#include "game/core/MapManager.h"
#include "game/entity/EntityName.h"
#include "game/entity/EntityTypes.h"
#include "net/Network.h"
#include "platform/IFileSystem.h"
#include "platform/ISocket.h"
#include "platform/ITimer.h"
#include "platform/Text.h"
#include "globals.h"
#include "structs.h"
#include "functions.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <queue>

extern "C" BYTE OffsetInventoryItems[];

namespace MUHelper
{
    namespace
    {
#ifdef _WIN32
        constexpr const char* kConfigPath = ".\\User\\MuHelper.ini";
#else
        constexpr const char* kConfigPath = "User/MuHelper.ini";
#endif
        constexpr int kSkillCount = 60;
        constexpr int kTerrainSize = 256;
        constexpr float kTerrainScale = 100.0f;
        constexpr int kInventoryItemSize = 64;
        constexpr int kInventoryWearSize = 12;
        constexpr int kMaxItem = 512;
        constexpr DWORD kMaxCharacterZen = 2000000000u;

        inline int MakeItemIndex(int section, int index) { return section * 32 + index; }
        inline int GetItemLevel(int rawLevel) { return (rawLevel >> 3) & 0x0F; }
        inline DWORD NowMs() { return static_cast<DWORD>(Platform::GetTimer().Ticks()); }

        inline bool IsConnectedGameServer()
        {
            return !gNetwork.IsConnectServerMode() &&
                   Platform::GetSocket().IsOpen(SocketClientSocket);
        }

        bool IsPlayerIdleAction(BYTE action)
        {
            return (action >= 1 && action <= 12);
        }

        bool IsPlayerWalkAction(BYTE action)
        {
            return (action >= 13 && action <= 33);
        }

        bool IsPlayerAttackAction(BYTE action)
        {
            return (action >= 34 && action <= 92 && action != 78);
        }

        inline CHARACTER* CharAt(int index)
        {
            if (!CharactersClient || index < 0 || index >= 400) return nullptr;
            BYTE* base = reinterpret_cast<BYTE*>(static_cast<uintptr_t>(CharactersClient));
            return AsCharacter(base + static_cast<size_t>(index) * CHARACTER_STRIDE);
        }

        inline ITEM_t* GroundItemAt(int index)
        {
            if (index < 0 || index >= 1000) return nullptr;
            return AsGroundItem(Items + static_cast<size_t>(index) * GROUND_ITEM_STRIDE);
        }

        inline ITEM* InventoryItemAt(int slot)
        {
            if (slot < 0 || slot >= kInventoryItemSize) return nullptr;
            return AsItem(OffsetInventoryItems + static_cast<size_t>(slot) * sizeof(ITEM));
        }

        inline int TileX(const OBJECT* obj) { return static_cast<int>(obj->Position[0] / kTerrainScale); }
        inline int TileY(const OBJECT* obj) { return static_cast<int>(obj->Position[1] / kTerrainScale); }
        inline int TileX(const CHARACTER* ch) { return TileX(&ch->Object); }
        inline int TileY(const CHARACTER* ch) { return TileY(&ch->Object); }

        inline int Distance2(int x, int y, int tx, int ty)
        {
            return (x - tx) * (x - tx) + (y - ty) * (y - ty);
        }

        int HeroViewportIndex()
        {
            if (!Hero || !CharactersClient) return -1;
            const uintptr_t h = reinterpret_cast<uintptr_t>(Hero);
            const uintptr_t base = static_cast<uintptr_t>(CharactersClient);
            if (h < base) return -1;
            const uintptr_t offset = h - base;
            if (offset >= static_cast<uintptr_t>(400) * CHARACTER_STRIDE || (offset % CHARACTER_STRIDE) != 0) return -1;
            return static_cast<int>(offset / CHARACTER_STRIDE);
        }

        bool CheckAttackLineTiles(int sx, int sy, int tx, int ty)
        {
            if (sx < 0 || sy < 0 || tx < 0 || ty < 0 || sx > 255 || sy > 255 || tx > 255 || ty > 255)
                return false;
            return Path_IsLineClear(sx, sy, tx, ty) != 0;
        }

        bool AttackLineClear(const CHARACTER* target)
        {
            if (!Hero || !target) return false;
            return CheckAttackLineTiles(TileX(AsCharacter(Hero)), TileY(AsCharacter(Hero)), TileX(target), TileY(target));
        }

        bool IsHelperWalkable(int x, int y)
        {
            if (x < 0 || x >= kTerrainSize || y < 0 || y >= kTerrainSize) return false;
            // Allow 0, TW_SAFEZONE(1), TW_CHARACTER(2); block walls/water/no-move bits.
            return (TerrainWall[y * kTerrainSize + x] & 0xFC) == 0;
        }

        void TrimActiveWalkPath()
        {
            if (!Hero) return;
            CHARACTER* hero = AsCharacter(Hero);
            if (!hero->Movement) return;
            const BYTE curPath = hero->PathCurrent;
            const BYTE pathNum = hero->PathNum;
            if (pathNum > curPath + 2)
                hero->PathNum = static_cast<BYTE>(curPath + 2);
        }

        bool LiveMonster(const CHARACTER* ch)
        {
            if (!ch) return false;
            return ch->Object.Live != 0 && ch->Object.Visible != 0 &&
                ch->Object.Kind == 2 && ch->Dead == 0 &&
                ch->MonsterIndex != 200; // No players, NPCs or soccer balls.
        }

        void StopHelperMovement()
        {
            if (!Hero) return;
            CHARACTER* hero = AsCharacter(Hero);
            const bool wasMoving = hero->Movement != 0;
            const BYTE action = hero->Object.CurrentAction;
            hero->MovementType = 0;
            hero->Movement = 0;
            hero->PathCurrent = 0;
            hero->PathSubstep = 0;
            hero->PathNum = 0;
            const bool walking = (hero->Object.Type == 390)
                ? IsPlayerWalkAction(action)
                : (wasMoving && action <= 1);
            if (walking && hero->Object.Live && !hero->Dead && gHeroVitals.GetCurrent(VITAL_LIFE) > 0)
                SetPlayerStop(hero);
        }

        DWORD PlayerMoney()
        {
            if (!CharacterMachine) return 0;
            const BYTE* cm = reinterpret_cast<const BYTE*>(CharacterMachine);
            DWORD money = 0;
            std::memcpy(&money, cm + 0x548, sizeof(DWORD));
            return money;
        }

        bool CanStoreDrop(const ITEM& drop, const ITEM_ATTRIBUTE& attr, DWORD playerMoney)
        {
            if (drop.Type == MakeItemIndex(14, 15))
                return playerMoney < kMaxCharacterZen;
            const int width = attr.Width;
            const int height = attr.Height;
            if (width < 1 || height < 1 || width > 8 || height > 8) return false;
            for (int y = 0; y + height <= 8; ++y)
            {
                for (int x = 0; x + width <= 8; ++x)
                {
                    bool empty = true;
                    for (int dy = 0; dy < height && empty; ++dy)
                    {
                        for (int dx = 0; dx < width; ++dx)
                        {
                            const int slot = (y + dy) * 8 + x + dx;
                            const ITEM* stored = InventoryItemAt(slot);
                            if (!stored || stored->Type != -1)
                            {
                                empty = false;
                                break;
                            }
                        }
                    }
                    if (empty) return true;
                }
            }
            return false;
        }

        void WriteRouteToHero(CHARACTER* hero, const BYTE route[33])
        {
            hero->PathCurrent = route[0];
            hero->PathSubstep = route[1];
            hero->PathNum = route[2];
            std::memcpy(hero->PathX, route + 3, 15);
            std::memcpy(hero->PathY, route + 18, 15);
        }

        bool Profile(ConfigData& config, const char* section, bool save)
        {
            auto& fs = Platform::GetFileSystem();
            if (save) fs.EnsureDirectory("User");

            struct IntField { const char* name; int* value; };
            IntField numbers[] = {
                {"HuntingRange", &config.iHuntingRange}, {"ReturnSeconds", &config.iMaxSecondsAway},
                {"BuffSeconds", &config.iBuffCastInterval}, {"HealPercent", &config.iHealThreshold},
                {"HPPercent", &config.iPotionThreshold}, {"MPPercent", &config.iManaThreshold},
                {"ObtainingRange", &config.iObtainingRange}
            };
            struct BoolField { const char* name; bool* value; };
            BoolField flags[] = {
                {"ReturnToPosition", &config.bReturnToOriginalPosition}, {"Combo", &config.bUseCombo},
                {"AutoAcceptParty", &config.bAutoAcceptParty}, {"AutoAcceptGuild", &config.bAutoAcceptGuild},
                {"PartyBuff", &config.bSupportParty}, {"AutoHeal", &config.bAutoHeal},
                {"HPPotion", &config.bUseHealPotion}, {"MPPotion", &config.bUseManaPotion},
                {"PreferLargeMana", &config.bPreferLargeMana}, {"Repair", &config.bRepairItem},
                {"PickAll", &config.bPickAllItems}, {"PickSelected", &config.bPickSelectItems},
                {"PickJewel", &config.bPickJewel}, {"PickZen", &config.bPickZen},
                {"PickExcellent", &config.bPickExcellent}, {"PickExtra", &config.bPickExtraItems},
                {"StackPickup", &config.bStackPickup}
            };

            bool result = true;
            const auto integer = [&](const char* key, int& value)
            {
                if (save)
                {
                    char text[24];
                    std::snprintf(text, sizeof(text), "%d", value);
                    if (!fs.WriteIniString(section, key, text, kConfigPath)) result = false;
                }
                else
                {
                    char defText[24], outText[64]{};
                    std::snprintf(defText, sizeof(defText), "%d", value);
                    fs.ReadIniString(section, key, defText, outText, sizeof(outText), kConfigPath);
                    value = std::atoi(outText);
                }
            };

            for (const auto& f : numbers) integer(f.name, *f.value);
            for (const auto& f : flags)
            {
                int value = *f.value ? 1 : 0;
                integer(f.name, value);
                *f.value = value != 0;
            }
            for (int i = 0; i < 3; ++i)
            {
                char key[32];
                std::snprintf(key, sizeof(key), "AttackSkill%d", i + 1); integer(key, config.aiSkill[i]);
                std::snprintf(key, sizeof(key), "SkillSeconds%d", i + 1); integer(key, config.aiSkillInterval[i]);
                std::snprintf(key, sizeof(key), "SkillMobs%d", i + 1); integer(key, config.aiSkillMobs[i]);
                std::snprintf(key, sizeof(key), "SkillPreCon%d", i + 1); integer(key, config.aiSkillPreCon[i]);
                std::snprintf(key, sizeof(key), "BuffSkill%d", i + 1); integer(key, config.aiBuff[i]);
            }
            if (save)
            {
                if (!fs.WriteIniString(section, "ExtraItems", config.extraItems.c_str(), kConfigPath)) result = false;
            }
            else
            {
                char text[128]{};
                fs.ReadIniString(section, "ExtraItems", "", text, sizeof(text), kConfigPath);
                config.extraItems = text;
            }
            config.Normalize();
            return result;
        }
    } // namespace

    CMuHelper g_MuHelper;

    CMuHelper::CMuHelper()
        : m_active(false), m_paused(false), m_world(-1), m_origX(0), m_origY(0),
          m_started(0), m_tick(0), m_away(0), m_potion(0), m_mana(0), m_heal(0),
          m_repair(0), m_combo(0), m_savedSkill(-1), m_selected(-1), m_item(-1), m_itemSince(0),
          m_itemIdentity(0), m_itemProgressX(0), m_itemProgressY(0), m_lastPick(0),
          m_pickPending(false), m_pickFailures(0), m_target(-1), m_targetKey(0),
          m_chaseTick(0), m_chaseSkill(0), m_chaseReach(0.0f),
          m_separateActive(false), m_separateTick(0), m_separateTries(0),
          m_chasePosX(0), m_chasePosY(0), m_routeFailed(false), m_routeTick(0),
          m_routeValid(false), m_supportTick(0), m_pickServerReady(false),
          m_moveDestX(-1), m_moveDestY(-1), m_moveDestDist(0.0f), m_moveDestChase(false),
          m_moveStepIdx(0), m_lastMoveCmdTick(0)
    {
        std::memset(m_name, 0, sizeof(m_name));
        std::memset(m_skillTick, 0, sizeof(m_skillTick));
        std::memset(m_buffTick, 0, sizeof(m_buffTick));
        std::memset(m_itemRetry, 0, sizeof(m_itemRetry));
        std::memset(m_itemRetryIdentity, 0, sizeof(m_itemRetryIdentity));
        std::memset(m_ignoredTargets, 0, sizeof(m_ignoredTargets));
        std::memset(m_ignoredKeys, 0, sizeof(m_ignoredKeys));
        std::memset(m_buffKeys, 0, sizeof(m_buffKeys));
    }

    void CMuHelper::Init()
    {
        // Hooks are wired directly in Mu-Linux source (Player_InputTick, Terrain_RenderTerrain, etc.).
    }

    bool CMuHelper::Ready() const
    {
        if (SceneFlag != 5 || !IsConnectedGameServer() || !Hero ||
            !CharacterAttribute || !CharacterMachine || !CharactersClient)
            return false;
        const CHARACTER* hero = AsCharacter(Hero);
        return hero->Object.Live != 0 && hero->Dead == 0 &&
               gHeroVitals.GetCurrent(VITAL_LIFE) > 0;
    }

    bool CMuHelper::EnsureCharacter()
    {
        if (!Ready()) return false;
        char name[11]{};
        const char* heroName = EntityName::Get(Hero);
        if (!heroName || !heroName[0]) return false;
        std::strncpy(name, heroName, 10);
        name[10] = '\0';

        if (std::memcmp(name, m_name, sizeof(name)) != 0)
        {
            Stop();
            std::memcpy(m_name, name, sizeof(name));
            m_section = "Char-";
            for (int i = 0; i < 10 && name[i]; ++i)
            {
                char hex[4];
                std::snprintf(hex, sizeof(hex), "%02X", static_cast<unsigned char>(name[i]));
                m_section += hex;
            }
            m_config = ConfigData();
            Profile(m_config, m_section.c_str(), false);
        }
        return true;
    }

    void CMuHelper::Load()
    {
        EnsureCharacter();
    }

    bool CMuHelper::Save()
    {
        if (!EnsureCharacter()) return false;
        m_config.Normalize();
        if (!Profile(m_config, m_section.c_str(), true)) return false;
        SendPickupOptions();
        return true;
    }

    bool CMuHelper::SaveConfig(const ConfigData& config)
    {
        if (!EnsureCharacter()) return false;
        ConfigData normalized = config;
        normalized.Normalize();
        if (!Profile(normalized, m_section.c_str(), true)) return false;
        m_config = normalized;
        std::memset(m_skillTick, 0, sizeof(m_skillTick));
        std::memset(m_buffTick, 0, sizeof(m_buffTick));
        m_combo = 0;
        m_routeValid = false; m_separateActive = false; m_target = -1; m_chaseTick = 0;
        ClearMovePath();
        std::memset(m_ignoredTargets, 0, sizeof(m_ignoredTargets));
        SendPickupOptions();
        return true;
    }

    void CMuHelper::Toggle()
    {
        if (m_active) { Stop(); return; }
        if (!EnsureCharacter() || GoldInputEnable || GuildInputEnable || ErrorMessage) return;
        CHARACTER* hero = AsCharacter(Hero);
        if (hero->SafeZone != 0)
        {
            UIChatLogWindow_AddText("", "MU Helper: hay ra khoi khu vuc an toan truoc.", 2);
            return;
        }
        m_config.Normalize();
        if (!m_config.aiSkill[0])
        {
            const std::vector<int> skills = GetSkills(false);
            if (!skills.empty()) m_config.aiSkill[0] = skills[0];
        }
        if (FindSkillSlot(m_config.aiSkill[0]) < 0)
        {
            UIChatLogWindow_AddText("", "MU Helper: hay chon 1 skill tan cong trong Cai dat (O).", 2);
            return;
        }
        Save(); // best-effort persist

        m_world = gMapManager.GetCurrentMap();
        m_origX = TileX(hero);
        m_origY = TileY(hero);
        m_started = NowMs();
        m_tick = m_started - 200;
        m_away = 0;
        m_combo = 0;
        m_savedSkill = hero->CurrentSkill;
        std::memset(m_skillTick, 0, sizeof(m_skillTick));
        std::memset(m_buffTick, 0, sizeof(m_buffTick));
        std::memset(m_itemRetry, 0, sizeof(m_itemRetry));
        m_item = -1;
        m_pickPending = false; m_lastPick = 0; m_itemIdentity = 0;
        m_routeValid = false; m_separateActive = false; m_target = -1; m_chaseTick = 0; m_supportTick = 0;
        ClearMovePath();
        std::memset(m_ignoredTargets, 0, sizeof(m_ignoredTargets));
        std::memset(m_buffKeys, 0, sizeof(m_buffKeys));
        m_active = true;
        m_paused = false;
        SendPickupOptions();
        UIChatLogWindow_AddText("", "MU Helper da bat. Z: tat, O: cai dat.", 1);
    }

    void CMuHelper::Stop()
    {
        if (m_active && Hero && SceneFlag == 5)
        {
            CHARACTER* hero = AsCharacter(Hero);
            if (m_savedSkill >= 0 && m_savedSkill < kSkillCount)
                hero->CurrentSkill = static_cast<BYTE>(m_savedSkill);
            if (static_cast<int>(SelectedCharacter) == m_selected)
                SelectedCharacter = -1;
            StopHelperMovement();
            UIChatLogWindow_AddText("", "MU Helper da tat.", 1);
        }
        m_active = false; m_paused = false; m_selected = -1; m_savedSkill = -1; m_item = -1;
        m_pickPending = false; m_lastPick = 0;
        m_routeValid = false; m_separateActive = false; m_target = -1; m_chaseTick = 0; m_supportTick = 0;
        ClearMovePath();
        SendPickupOptions();
    }

    void CMuHelper::UpdateState()
    {
        if (m_active && (!Ready() || gMapManager.GetCurrentMap() != m_world || AsCharacter(Hero)->SafeZone != 0))
            Stop();
    }

    void CMuHelper::ResetSession()
    {
        Stop();
        std::memset(m_name, 0, sizeof(m_name));
        m_section.clear();
        m_pickServerReady = false;
        g_MuHelperUI.Close();
    }

    DWORD CMuHelper::ElapsedSeconds() const
    {
        return m_active ? (NowMs() - m_started) / 1000u : 0u;
    }

    int CMuHelper::FindSkillSlot(int skill) const
    {
        if (!skill || !CharacterAttribute) return -1;
        const BYTE* ca = reinterpret_cast<const BYTE*>(CharacterAttribute);
        for (int i = 0; i < kSkillCount; ++i)
        {
            if (ca[0x57 + i] == static_cast<BYTE>(skill))
                return i;
        }
        return -1;
    }

    int CMuHelper::GetSkillHotkey(int skill) const
    {
        const int slot = FindSkillSlot(skill);
        const int heroIndex = static_cast<int>(SelectedHero);
        if (slot < 0 || heroIndex < 0 || heroIndex >= 4 || !CharacterAttribute) return -1;
        const BYTE* ca = reinterpret_cast<const BYTE*>(CharacterAttribute);
        const int key = ca[0xD7 + heroIndex * 64 + slot];
        return key <= 9 ? key : -1;
    }

    std::string CMuHelper::ItemDisplayName(int type, int /*level*/) const
    {
        const uintptr_t base = ItemAttribute_Base();
        if (type < 0 || type >= kMaxItem || !base) return std::string();
        const ITEM_ATTRIBUTE* attr = reinterpret_cast<const ITEM_ATTRIBUTE*>(base + static_cast<size_t>(type) * sizeof(ITEM_ATTRIBUTE));
        size_t len = 0;
        while (len < sizeof(attr->Name) && attr->Name[len] != '\0') ++len;
        return std::string(attr->Name, len);
    }

    int CMuHelper::GetTripleShotConeAngle(int sx, int sy, int fallback) const
    {
        if (!m_active || m_paused || CurrentSkill != SKILL_TRIPLE_SHOT) return fallback;
        const int selected = static_cast<int>(SelectedCharacter);
        const CHARACTER* ch = CharAt(selected);
        if (!ch || !ch->Object.Live || ch->Dead || ch->Object.Kind != 2 ||
            m_target < 0 || ch->Key != m_targetKey)
            return fallback;
        const int angle = TripleShotConeAngle(sx, sy, TileX(ch), TileY(ch));
        return angle >= 0 ? angle : fallback;
    }

    int CMuHelper::GetPowerSlashConeAngle(int sx, int sy, int fallback) const
    {
        if (!m_active || m_paused || CurrentSkill != SKILL_POWER_SLASH) return fallback;
        const int selected = static_cast<int>(SelectedCharacter);
        const CHARACTER* ch = CharAt(selected);
        if (!ch || !ch->Object.Live || ch->Dead || ch->Object.Kind != 2 ||
            m_target < 0 || ch->Key != m_targetKey)
            return fallback;
        const int angle = TripleShotConeAngle(sx, sy, TileX(ch), TileY(ch));
        return angle >= 0 ? angle : fallback;
    }

    std::vector<int> CMuHelper::GetSkills(bool buffs) const
    {
        std::vector<int> result;
        if (!CharacterAttribute) return result;
        const BYTE* ca = reinterpret_cast<const BYTE*>(CharacterAttribute);
        for (int i = 0; i < kSkillCount; ++i)
        {
            const int skill = ca[0x57 + i];
            if ((buffs ? IsBuffSkill(skill) : IsAttackSkill(skill)) &&
                std::find(result.begin(), result.end(), skill) == result.end())
            {
                result.push_back(skill);
            }
        }
        return result;
    }

    bool CMuHelper::SeparateTripleShotTarget(int target)
    {
        const CHARACTER* obj = CharAt(target);
        if (!obj || !Hero) return false;
        CHARACTER* hero = AsCharacter(Hero);
        const DWORD now = NowMs();
        const int sx = TileX(hero), sy = TileY(hero);
        const int tx = TileX(obj), ty = TileY(obj);
        const auto giveUp = [&]()
        {
            m_ignoredTargets[target] = now;
            m_ignoredKeys[target] = obj->Key;
            m_separateActive = false; m_routeValid = false; m_target = -1; m_chaseTick = 0;
            ClearMovePath();
            StopHelperMovement();
            return false;
        };
        if (m_separateActive)
        {
            if (hero->Movement)
            {
                if (now - m_separateTick >= 3000) return giveUp();
                return false;
            }
            m_separateActive = false; m_chaseTick = 0;
        }
        if (sx != tx || sy != ty) { m_separateTries = 0; return true; }
        const BYTE action = hero->Object.CurrentAction;
        if (hero->Object.Type == 390 && IsPlayerAttackAction(action)) return false;
        if (hero->Movement) return false;
        if (m_separateTries >= 2) return giveUp();

        const int offsets[8][2] = {{2,0},{0,2},{-2,0},{0,-2},{2,2},{-2,2},{-2,-2},{2,-2}};
        int bestScore = -1, bestX = -1, bestY = -1;
        BYTE bestRoute[33]{};
        for (int i = 0; i < 8; ++i)
        {
            const int x = sx + offsets[i][0], y = sy + offsets[i][1];
            if (x < 0 || y < 0 || x > 255 || y > 255 || (TerrainWall[y * 256 + x] & 4)) continue;
            if (!Path_IsLineClear(sx, sy, x, y)) continue;
            int clearance = 64;
            for (int n = 0; n < kMaxViewport; ++n)
            {
                const CHARACTER* monster = CharAt(n);
                if (LiveMonster(monster))
                    clearance = (std::min)(clearance, Distance2(x, y, TileX(monster), TileY(monster)));
            }
            if (clearance <= 1) continue;
            const int score = clearance * 16 - Distance2(sx, sy, x, y);
            if (score <= bestScore) continue;
            BYTE route[64]{};
            if (!Path_FindRoute(sx, sy, x, y, route, 0.0f) || route[2] < 2 || route[2] > 15) continue;
            bestScore = score; bestX = x; bestY = y;
            std::memcpy(bestRoute, route, sizeof(bestRoute));
        }
        if (bestX < 0) return giveUp();
        bestRoute[0] = bestRoute[1] = 0;
        WriteRouteToHero(hero, bestRoute);
        TargetX = bestX; TargetY = bestY;
        hero->MovementType = 0;
        m_routeValid = false; m_separateActive = true; m_separateTick = now; ++m_separateTries;
        m_chaseSkill = SKILL_TRIPLE_SHOT; m_chaseTick = 0;
        ClearMovePath();
        m_lastMoveCmdTick = now;
        Combat_SendMovePathPacket(hero, &hero->Object);
        return false;
    }

    bool CMuHelper::Cast(int skill, int target)
    {
        const int slot = FindSkillSlot(skill);
        CHARACTER* obj = CharAt(target);
        if (slot < 0 || !obj || !Hero || !obj->Object.Live || obj->Dead) return false;

        CHARACTER* hero = AsCharacter(Hero);
        char name[256]{};
        int mana = 0, distance = 0, ag = 0;
        GetSkillInformation(skill, 0, name, &mana, &distance, &ag);
        if (mana > 0 && gHeroVitals.GetCurrent(VITAL_MANA) < static_cast<DWORD>(mana)) return false;
        if (ag > 0 && gHeroVitals.GetCurrent(VITAL_AG) < static_cast<DWORD>(ag)) return false;
        if (skill == SKILL_TRIPLE_SHOT && !SeparateTripleShotTarget(target)) return false;

        if (IsAttackSkill(skill))
        {
            const float reach = distance > 2 ? static_cast<float>(distance - 1) : 1.5f;
            m_chaseReach = reach;
            const float dx = (obj->Object.Position[0] - hero->Object.Position[0]) / kTerrainScale;
            const float dy = (obj->Object.Position[1] - hero->Object.Position[1]) / kTerrainScale;
            const bool lineClear = AttackLineClear(obj);
            if (dx * dx + dy * dy > reach * reach || !lineClear)
            {
                const DWORD now = NowMs();
                const int px = TileX(hero), py = TileY(hero);
                if (!m_chaseTick) m_chaseSkill = skill;
                const BYTE action = hero->Object.CurrentAction;
                if (hero->Object.Type == 390 && IsPlayerAttackAction(action))
                {
                    m_chaseTick = now; m_chasePosX = px; m_chasePosY = py;
                    return false;
                }
                if (!m_chaseTick || px != m_chasePosX || py != m_chasePosY)
                {
                    m_chaseTick = now; m_chasePosX = px; m_chasePosY = py;
                }
                if (now - m_chaseTick < 3000)
                {
                    MoveTo(TileX(obj), TileY(obj), lineClear ? reach - 0.5f : 0.0f, true);
                    return false;
                }
                m_ignoredTargets[target] = now;
                m_ignoredKeys[target] = obj->Key;
                m_routeValid = false; m_separateActive = false; m_target = -1; m_chaseTick = 0;
                ClearMovePath();
                StopHelperMovement();
                return false;
            }
            m_chaseTick = 0;
        }

        const bool player = (hero->Object.Type == 390);
        BYTE action = hero->Object.CurrentAction;
        if ((player && IsPlayerWalkAction(action)) ||
            (hero->Movement && (!player || IsPlayerIdleAction(action))))
        {
            ClearMovePath();
            hero->Movement = 0;
            hero->MovementType = 0;
            hero->PathCurrent = hero->PathSubstep = hero->PathNum = 0;
            SetPlayerStop(hero);
            action = hero->Object.CurrentAction;
        }
        if (player ? (!IsPlayerIdleAction(action) && action != 78) : action > 1)
            return false;

        const bool selfManaShield = (skill == SKILL_MANA_SHIELD && obj == hero);
        m_selected = selfManaShield ? -1 : target;
        SelectedCharacter = m_selected;
        TargetX = TileX(obj);
        TargetY = TileY(obj);
        hero->CurrentSkill = static_cast<BYTE>(slot);
        DAT_07d78098 = 1;
        DAT_07d7809c = static_cast<DWORD>(slot);
        MovementSkillTarget = static_cast<DWORD>(target);
        CurrentSkill = static_cast<DWORD>(skill);
        hero->TargetPosition[0] = obj->Object.Position[0];
        hero->TargetPosition[1] = obj->Object.Position[1];
        hero->TargetPosition[2] = obj->Object.Position[2];
        return true;
    }

    void CMuHelper::SkillProc(void* character)
    {
        CMuHelper& helper = g_MuHelper;
        if (!helper.m_active)
        {
            Combat_DispatchHeroSkillAttack(character);
            return;
        }
        if (!helper.Ready() || gMapManager.GetCurrentMap() != helper.m_world ||
            AsCharacter(Hero)->SafeZone != 0)
        {
            helper.Stop();
            Combat_DispatchHeroSkillAttack(character);
            return;
        }
        if (g_MuHelperUI.IsOpen() || GoldInputEnable || GuildInputEnable || HasBlockingActivity())
        {
            if (!helper.m_paused)
            {
                StopHelperMovement();
                helper.m_routeValid = false;
                helper.ClearMovePath();
                helper.m_paused = true;
            }
            Combat_DispatchHeroSkillAttack(character);
            return;
        }
        if (helper.m_paused)
        {
            helper.m_chaseTick = 0;
            helper.m_itemSince = NowMs();
            helper.m_away = 0;
        }
        helper.m_paused = false;

        const DWORD right = MouseRButton;
        const DWORD push = MouseRButtonPush;
        const char autoAttack = m_bAutoAttack;
        const DWORD mouseOnWindow = MouseOnWindow;

        MouseOnWindow = 0;
        m_bAutoAttack = 0;
        MouseRButton = 0;
        MouseRButtonPush = 0;

        const DWORD now = NowMs();
        if (now - helper.m_tick < 200)
        {
            helper.TickSmoothMove(now);
        }
        bool cast = false;
        if (now - helper.m_tick >= 200)
        {
            helper.m_tick = now;
            cast = helper.Work(now);
        }

        MouseRButton = cast ? 1 : 0;
        MouseRButtonPush = cast ? 1 : 0;
        Combat_DispatchHeroSkillAttack(character);

        m_bAutoAttack = autoAttack;
        MouseOnWindow = mouseOnWindow;
        MouseRButton = right;
        MouseRButtonPush = push;
    }

    bool CMuHelper::RecoverHealth(DWORD now)
    {
        const auto potion = [&](int first, int last) -> bool
        {
            for (int i = 0; i < kInventoryItemSize; ++i)
            {
                const ITEM* item = InventoryItemAt(i);
                if (item && item->Type >= MakeItemIndex(14, first) &&
                    item->Type <= MakeItemIndex(14, last) && item->Durability > 0)
                {
                    const BYTE packet[5] = {
                        0xC1, 5, 0x26,
                        static_cast<BYTE>(i + kInventoryWearSize), 0
                    };
                    gNetwork.Send(packet, sizeof(packet));
                    return true;
                }
            }
            return false;
        };

        const DWORD curHP = gHeroVitals.GetCurrent(VITAL_LIFE);
        const DWORD maxHP = gHeroVitals.GetMax(VITAL_LIFE);
        const DWORD curMP = gHeroVitals.GetCurrent(VITAL_MANA);
        const DWORD maxMP = gHeroVitals.GetMax(VITAL_MANA);

        if (m_config.bUseHealPotion && maxHP > 0 && now - m_potion >= 1000 &&
            static_cast<uint64_t>(curHP) * 100 < static_cast<uint64_t>(maxHP) * static_cast<uint64_t>(m_config.iPotionThreshold))
        {
            m_potion = now;
            potion(0, 3);
        }
        if (m_config.bUseManaPotion && maxMP > 0 && now - m_mana >= 1000 &&
            static_cast<uint64_t>(curMP) * 100 < static_cast<uint64_t>(maxMP) * static_cast<uint64_t>(m_config.iManaThreshold))
        {
            m_mana = now;
            if (m_config.bPreferLargeMana)
            {
                if (!potion(6, 6) && !potion(5, 5)) potion(4, 4);
            }
            else
            {
                potion(4, 6);
            }
        }
        if (m_config.bAutoHeal && maxHP > 0 && now - m_heal >= 2000 &&
            (!m_supportTick || now - m_supportTick >= 800) &&
            static_cast<uint64_t>(curHP) * 100 < static_cast<uint64_t>(maxHP) * static_cast<uint64_t>(m_config.iHealThreshold))
        {
            m_heal = now;
            if (Cast(SKILL_HEAL, HeroViewportIndex()))
            {
                m_supportTick = now;
                return true;
            }
        }
        return false;
    }

    bool CMuHelper::Buff(DWORD now)
    {
        if (!Hero) return false;
        const CHARACTER* hero = AsCharacter(Hero);
        const int self = HeroViewportIndex();

        for (int i = 0; i < 3; ++i)
        {
            const int skill = m_config.aiBuff[i];
            if (!IsBuffSkill(skill) || FindSkillSlot(skill) < 0) continue;

            for (int member = 0; member < 6; ++member)
            {
                if (member && (!m_config.bSupportParty || member > PartyNumber || skill == SKILL_GREATER_LIFE))
                    break;
                int target = self;
                if (member)
                {
                    target = -1;
                    const char* partyName = reinterpret_cast<const char*>(Party + (member - 1) * 36);
                    for (int slot = 0; slot < kMaxViewport; ++slot)
                    {
                        const CHARACTER* candidate = CharAt(slot);
                        if (candidate && candidate->Object.Live && candidate->Object.Kind == 1 &&
                            std::strncmp(EntityName::Get(candidate), partyName, 10) == 0)
                        {
                            target = slot;
                            break;
                        }
                    }
                }
                if (target < 0 || target >= kMaxViewport || (member && target == self)) continue;
                const CHARACTER* obj = CharAt(target);
                if (!obj || !obj->Object.Live || obj->Object.Kind != 1 || obj->Dead ||
                    Distance2(TileX(hero), TileY(hero), TileX(obj), TileY(obj)) > 36)
                    continue;

                const WORD key = obj->Key;
                if (m_buffKeys[i][member] != key)
                {
                    m_buffKeys[i][member] = key;
                    m_buffTick[i][member] = 0;
                }

                const DWORD mask = (skill == SKILL_GREATER_DEFENSE) ? STATE_DEFENSE :
                                   (skill == SKILL_GREATER_DAMAGE)  ? STATE_ATTACK :
                                   (skill == SKILL_GREATER_LIFE)    ? STATE_ADD_LIFE :
                                   (skill == SKILL_MANA_SHIELD)     ? STATE_REDUCE_MAGICDEFENSE : 0u;
                DWORD state = 0;
                std::memcpy(&state, reinterpret_cast<const BYTE*>(obj) + 120, sizeof(DWORD));
                const bool effectMissing = (mask != 0) && ((state & mask) == 0);
                const DWORD wait = effectMissing ? 1500u : static_cast<DWORD>(m_config.iBuffCastInterval * 1000);
                if (m_buffTick[i][member] && now - m_buffTick[i][member] < wait) continue;
                if (!m_buffTick[i][member] && mask && !effectMissing)
                {
                    m_buffTick[i][member] = now;
                    continue;
                }
                if (Cast(skill, target))
                {
                    m_buffTick[i][member] = now;
                    m_supportTick = now;
                    return true;
                }
            }
        }
        return false;
    }

    int CMuHelper::GetNearestTarget(int& count, int& attackingCount, DWORD now) const
    {
        if (!Hero) return -1;
        const CHARACTER* hero = AsCharacter(Hero);
        int target = -1;
        int best = m_config.iHuntingRange * m_config.iHuntingRange + 1;
        count = 0;
        attackingCount = 0;
        int locked = -1;

        for (int i = 0; i < kMaxViewport; ++i)
        {
            const CHARACTER* obj = CharAt(i);
            if (!obj) continue;
            const WORD key = obj->Key;
            const bool sameTarget = (m_target >= 0 && key == m_targetKey);
            if (!obj->Object.Live || obj->Object.Kind != 2 || obj->Dead || obj->MonsterIndex == 200)
                continue;
            if (!sameTarget && !LiveMonster(obj)) continue;
            if (m_ignoredTargets[i] && m_ignoredKeys[i] == key && now - m_ignoredTargets[i] < 5000)
                continue;

            const int distance = Distance2(TileX(hero), TileY(hero), TileX(obj), TileY(obj));
            if (sameTarget && distance <= MaxHelperRange * MaxHelperRange)
                locked = i;

            if (distance <= m_config.iHuntingRange * m_config.iHuntingRange)
            {
                ++count;
                const BYTE monsterAction = obj->Object.CurrentAction;
                if (distance <= 4 || monsterAction == 3 || monsterAction == 4)
                    ++attackingCount;
                if (distance < best) { best = distance; target = i; }
            }
        }

        const int selected = locked >= 0 ? locked : target;
        if (selected < 0 || AttackLineClear(CharAt(selected))) return selected;

        float reach = (m_chaseTick && m_chaseReach > 0.0f) ? m_chaseReach : 0.0f;
        if (reach == 0.0f)
        {
            int skill = 0;
            for (int i = 0; i < 3; ++i)
            {
                if (FindSkillSlot(m_config.aiSkill[i]) >= 0) { skill = m_config.aiSkill[i]; break; }
            }
            if (!skill) return selected;
            char name[256]{};
            int mana = 0, range = 0, ag = 0;
            GetSkillInformation(skill, 0, name, &mana, &range, &ag);
            reach = range > 2 ? static_cast<float>(range - 1) : 1.5f;
        }

        int available = -1;
        float nearest = reach * reach + 0.001f;
        for (int i = 0; i < kMaxViewport; ++i)
        {
            const CHARACTER* obj = CharAt(i);
            if (!LiveMonster(obj)) continue;
            if (m_ignoredTargets[i] && m_ignoredKeys[i] == obj->Key && now - m_ignoredTargets[i] < 5000)
                continue;
            if (Distance2(TileX(hero), TileY(hero), TileX(obj), TileY(obj)) >
                m_config.iHuntingRange * m_config.iHuntingRange)
                continue;
            const float dx = (obj->Object.Position[0] - hero->Object.Position[0]) / kTerrainScale;
            const float dy = (obj->Object.Position[1] - hero->Object.Position[1]) / kTerrainScale;
            const float distance = dx * dx + dy * dy;
            if (distance < nearest && AttackLineClear(obj))
            {
                nearest = distance;
                available = i;
            }
        }
        return available >= 0 ? available : selected;
    }

    void CMuHelper::ClearMovePath()
    {
        m_movePath.clear();
        m_moveDestX = -1;
        m_moveDestY = -1;
        m_moveDestDist = 0.0f;
        m_moveDestChase = false;
        m_moveStepIdx = 0;
    }

    bool CMuHelper::BuildSmoothPath(int startX, int startY, int destX, int destY, float distance, bool chase)
    {
        ClearMovePath();
        if (startX < 0 || startX >= kTerrainSize || startY < 0 || startY >= kTerrainSize ||
            destX < 0 || destX >= kTerrainSize || destY < 0 || destY >= kTerrainSize)
            return false;

        const float distSq = distance > 0.0f ? (distance * distance) : 0.0f;
        const auto reachedGoal = [&](int px, int py) -> bool
        {
            if (distance <= 0.0f) return px == destX && py == destY;
            return static_cast<float>(Distance2(px, py, destX, destY)) <= distSq &&
                   (!chase || CheckAttackLineTiles(px, py, destX, destY));
        };

        if (reachedGoal(startX, startY))
        {
            m_movePath.push_back({startX, startY});
            m_moveDestX = destX; m_moveDestY = destY;
            m_moveDestDist = distance; m_moveDestChase = chase;
            m_moveStepIdx = 0;
            return true;
        }

        static WORD visitedGen[kTerrainSize][kTerrainSize]{};
        static WORD prevPacked[kTerrainSize][kTerrainSize]{};
        static WORD currentGen = 0;
        if (++currentGen == 0)
        {
            std::memset(visitedGen, 0, sizeof(visitedGen));
            currentGen = 1;
        }

        const int margin = 24;
        const int minX = (std::max)(0, (std::min)(startX, destX) - margin);
        const int maxX = (std::min)(kTerrainSize - 1, (std::max)(startX, destX) + margin);
        const int minY = (std::max)(0, (std::min)(startY, destY) - margin);
        const int maxY = (std::min)(kTerrainSize - 1, (std::max)(startY, destY) + margin);

        static const int dx[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
        static const int dy[8] = { -1, 0, 1, 0, -1, 1, 1, -1 };

        std::queue<MoveTile> q;
        MoveTile startPt{ startX, startY };
        q.push(startPt);
        visitedGen[startX][startY] = currentGen;
        prevPacked[startX][startY] = static_cast<WORD>((startY << 8) | startX);

        bool found = false;
        int goalX = destX, goalY = destY;
        while (!q.empty())
        {
            const MoveTile cur = q.front();
            q.pop();
            if (reachedGoal(cur.x, cur.y))
            {
                found = true;
                goalX = cur.x; goalY = cur.y;
                break;
            }
            for (int dir = 0; dir < 8; ++dir)
            {
                const int nx = cur.x + dx[dir];
                const int ny = cur.y + dy[dir];
                if (nx < minX || nx > maxX || ny < minY || ny > maxY) continue;
                if (visitedGen[nx][ny] == currentGen) continue;

                const bool isExactDest = (distance <= 0.0f && nx == destX && ny == destY);
                if (!IsHelperWalkable(nx, ny))
                {
                    if (!isExactDest || (TerrainWall[ny * kTerrainSize + nx] & 0x0C) != 0)
                        continue;
                }
                if (dir >= 4)
                {
                    if (!IsHelperWalkable(cur.x + dx[dir], cur.y) || !IsHelperWalkable(cur.x, cur.y + dy[dir]))
                        continue;
                }
                visitedGen[nx][ny] = currentGen;
                prevPacked[nx][ny] = static_cast<WORD>((cur.y << 8) | cur.x);
                q.push({nx, ny});
            }
        }
        if (!found) return false;

        int px = goalX, py = goalY;
        while (px != startX || py != startY)
        {
            m_movePath.push_back({px, py});
            const WORD packed = prevPacked[px][py];
            const int prevX = packed & 0xFF;
            const int prevY = (packed >> 8) & 0xFF;
            if (prevX == px && prevY == py) break;
            px = prevX; py = prevY;
        }
        m_movePath.push_back(startPt);
        std::reverse(m_movePath.begin(), m_movePath.end());

        m_moveDestX = destX; m_moveDestY = destY;
        m_moveDestDist = distance; m_moveDestChase = chase;
        m_moveStepIdx = 0;
        return m_movePath.size() >= 2;
    }

    void CMuHelper::TickSmoothMove(DWORD now)
    {
        if (!Hero) return;
        const CHARACTER* hero = AsCharacter(Hero);
        if (hero->Object.Type == 390 && IsPlayerAttackAction(hero->Object.CurrentAction))
            return;

        if (m_item >= 0 && m_item < 1000 && !m_pickPending)
        {
            const ITEM_t* drop = GroundItemAt(m_item);
            if (drop && drop->Object.Live)
            {
                const int ix = TileX(&drop->Object);
                const int iy = TileY(&drop->Object);
                const DWORD identity = static_cast<DWORD>(drop->Item.Type + 1) |
                    (static_cast<DWORD>(ix & 255) << 10) |
                    (static_cast<DWORD>(iy & 255) << 18);
                if (identity == m_itemIdentity && (TileX(hero) != ix || TileY(hero) != iy))
                    MoveTo(ix, iy, 0.0f, false);
            }
            return;
        }

        if (m_supportTick && now - m_supportTick < 800) return;

        if (m_chaseTick && !m_separateActive && m_target >= 0 && m_target < kMaxViewport)
        {
            const CHARACTER* target = CharAt(m_target);
            if (target && target->Object.Live && !target->Dead && target->Key == m_targetKey)
            {
                const float dx = (target->Object.Position[0] - hero->Object.Position[0]) / kTerrainScale;
                const float dy = (target->Object.Position[1] - hero->Object.Position[1]) / kTerrainScale;
                const float reach = m_chaseReach;
                const bool lineClear = AttackLineClear(target);
                if (dx * dx + dy * dy > reach * reach || !lineClear)
                    MoveTo(TileX(target), TileY(target), lineClear ? reach - 0.5f : 0.0f, true);
            }
            return;
        }

        if (m_target < 0 && m_item < 0 && m_config.bReturnToOriginalPosition &&
            !m_movePath.empty() && m_moveDestX == m_origX && m_moveDestY == m_origY &&
            Distance2(TileX(hero), TileY(hero), m_origX, m_origY) > 1)
        {
            MoveTo(m_origX, m_origY, 1.0f, false);
        }
    }

    bool CMuHelper::MoveTo(int x, int y, float distance, bool chase)
    {
        if (!Hero || x < 0 || x >= kTerrainSize || y < 0 || y >= kTerrainSize) return false;
        CHARACTER* hero = AsCharacter(Hero);
        const int heroX = TileX(hero);
        const int heroY = TileY(hero);
        const float distSq = distance > 0.0f ? (distance * distance) : 0.0f;
        const auto satisfiesDest = [&](int px, int py) -> bool
        {
            if (distance <= 0.0f) return px == x && py == y;
            return static_cast<float>(Distance2(px, py, x, y)) <= distSq &&
                   (!chase || CheckAttackLineTiles(px, py, x, y));
        };
        if (satisfiesDest(heroX, heroY)) return false;

        const DWORD now = NowMs();
        const bool isMoving = (hero->Movement != 0);
        int anchorX = heroX, anchorY = heroY;
        int nextNodeX = -1, nextNodeY = -1;
        bool hasNextNode = false;
        BYTE preserveFloat = 0;

        if (isMoving)
        {
            const BYTE curPath = hero->PathCurrent;
            const BYTE curFloat = hero->PathSubstep;
            const BYTE pathNum = hero->PathNum;
            if (pathNum < 2 || curPath + 2 < pathNum) return true;
            const int segEndX = hero->PathX[pathNum - 1];
            const int segEndY = hero->PathY[pathNum - 1];
            if (satisfiesDest(segEndX, segEndY)) return true;
            if (now - m_lastMoveCmdTick < 220) return true;
            if (curPath < pathNum)
            {
                anchorX = hero->PathX[curPath];
                anchorY = hero->PathY[curPath];
                preserveFloat = (curFloat <= 3) ? curFloat : 0;
                if (curPath + 1 < pathNum)
                {
                    nextNodeX = hero->PathX[curPath + 1];
                    nextNodeY = hero->PathY[curPath + 1];
                    hasNextNode = (std::abs(nextNodeX - anchorX) <= 1 && std::abs(nextNodeY - anchorY) <= 1);
                }
            }
        }
        else
        {
            if (chase && m_routeValid && m_routeFailed && now - m_routeTick < 400) return false;
            if (now - m_lastMoveCmdTick < 130) return true;
        }

        const auto findClosestOnPath = [&](int tx, int ty, size_t& outIdx, int& outDistSq)
        {
            outIdx = m_moveStepIdx;
            outDistSq = 999999;
            if (m_movePath.empty()) return;
            const size_t searchStart = (m_moveStepIdx > 12) ? (m_moveStepIdx - 12) : 0;
            const size_t searchEnd = (std::min)(m_movePath.size(), m_moveStepIdx + 24);
            for (size_t i = searchStart; i < searchEnd; ++i)
            {
                const int d2 = Distance2(m_movePath[i].x, m_movePath[i].y, tx, ty);
                if (d2 <= outDistSq) { outDistSq = d2; outIdx = i; }
            }
        };

        const bool destMatches = (m_movePath.size() >= 2 &&
            m_moveDestX == x && m_moveDestY == y &&
            std::fabs(m_moveDestDist - distance) <= 0.25f &&
            m_moveDestChase == chase);

        BYTE route[33]{};
        int count = 0;
        BYTE outFloat = 0;
        bool builtFromCache = false;

        if (destMatches)
        {
            size_t bestIdx = 0;
            int bestDistSq = 999999;
            findClosestOnPath(anchorX, anchorY, bestIdx, bestDistSq);
            if (bestDistSq <= 4 && bestIdx + 1 < m_movePath.size())
            {
                m_moveStepIdx = bestIdx;
                route[3 + count] = static_cast<BYTE>(anchorX);
                route[18 + count] = static_cast<BYTE>(anchorY);
                ++count;

                size_t idx = m_moveStepIdx;
                if (m_movePath[idx].x == anchorX && m_movePath[idx].y == anchorY) ++idx;
                if (idx < m_movePath.size() &&
                    std::abs(m_movePath[idx].x - anchorX) <= 1 &&
                    std::abs(m_movePath[idx].y - anchorY) <= 1)
                {
                    constexpr int maxNodes = 9;
                    while (idx < m_movePath.size() && count < maxNodes)
                    {
                        const int prevX = route[3 + count - 1];
                        const int prevY = route[18 + count - 1];
                        const int nx = m_movePath[idx].x;
                        const int ny = m_movePath[idx].y;
                        if (std::abs(nx - prevX) > 1 || std::abs(ny - prevY) > 1) break;
                        route[3 + count] = static_cast<BYTE>(nx);
                        route[18 + count] = static_cast<BYTE>(ny);
                        ++count;
                        ++idx;
                    }
                }
                if (count >= 2)
                {
                    if (isMoving && hasNextNode && route[4] == nextNodeX && route[19] == nextNodeY)
                    {
                        outFloat = preserveFloat;
                        builtFromCache = true;
                        m_moveStepIdx = bestIdx + 1;
                    }
                    else if (!isMoving || !hasNextNode)
                    {
                        outFloat = 0;
                        builtFromCache = true;
                        m_moveStepIdx = bestIdx + 1;
                    }
                    else
                    {
                        count = 0;
                    }
                }
            }
        }

        if (!builtFromCache)
        {
            count = 0;
            if (isMoving && hasNextNode)
            {
                if (!BuildSmoothPath(nextNodeX, nextNodeY, x, y, distance, chase) || m_movePath.size() < 2)
                    return true;
                route[3 + count] = static_cast<BYTE>(anchorX);
                route[18 + count] = static_cast<BYTE>(anchorY);
                ++count;
                constexpr int maxNodes = 9;
                for (size_t idx = 0; idx < m_movePath.size() && count < maxNodes; ++idx)
                {
                    const int prevX = route[3 + count - 1];
                    const int prevY = route[18 + count - 1];
                    const int nx = m_movePath[idx].x;
                    const int ny = m_movePath[idx].y;
                    if (std::abs(nx - prevX) > 1 || std::abs(ny - prevY) > 1) break;
                    route[3 + count] = static_cast<BYTE>(nx);
                    route[18 + count] = static_cast<BYTE>(ny);
                    ++count;
                }
                outFloat = (count >= 2 && route[4] == nextNodeX && route[19] == nextNodeY) ? preserveFloat : 0;
                m_moveStepIdx = 0;
            }
            else if (BuildSmoothPath(anchorX, anchorY, x, y, distance, chase) && m_movePath.size() >= 2)
            {
                constexpr int maxNodes = 9;
                for (size_t idx = 0; idx < m_movePath.size() && count < maxNodes; ++idx)
                {
                    if (count > 0)
                    {
                        const int prevX = route[3 + count - 1];
                        const int prevY = route[18 + count - 1];
                        if (std::abs(m_movePath[idx].x - prevX) > 1 || std::abs(m_movePath[idx].y - prevY) > 1)
                            break;
                    }
                    route[3 + count] = static_cast<BYTE>(m_movePath[idx].x);
                    route[18 + count] = static_cast<BYTE>(m_movePath[idx].y);
                    ++count;
                }
                outFloat = 0;
                m_moveStepIdx = 1;
            }
        }

        if (count >= 2)
        {
            route[0] = 0;
            route[1] = outFloat;
            route[2] = static_cast<BYTE>(count);
            TargetX = route[3 + count - 1];
            TargetY = route[18 + count - 1];
            WriteRouteToHero(hero, route);
            hero->MovementType = 0;
            m_routeValid = chase;
            m_routeFailed = false;
            m_routeTick = now;
            m_lastMoveCmdTick = now;
            Combat_SendMovePathPacket(hero, &hero->Object);
            return true;
        }

        if (isMoving) return true;

        BYTE fallback[64]{};
        if (!Path_FindRoute(heroX, heroY, x, y, fallback, distance) ||
            fallback[2] < 2 || fallback[2] > 15)
        {
            if (chase) { m_routeValid = true; m_routeFailed = true; m_routeTick = now; }
            return false;
        }
        if (fallback[2] > 9) fallback[2] = 9;
        fallback[0] = fallback[1] = 0;
        TargetX = fallback[3 + fallback[2] - 1];
        TargetY = fallback[18 + fallback[2] - 1];
        WriteRouteToHero(hero, fallback);
        hero->MovementType = 0;
        m_routeValid = chase; m_routeFailed = false; m_routeTick = now;
        m_lastMoveCmdTick = now;
        Combat_SendMovePathPacket(hero, &hero->Object);
        return true;
    }

    bool CMuHelper::AutoAcceptRequest(BYTE head, const BYTE* packet, int size)
    {
        if (!m_active || m_paused || SceneFlag != 5 || !IsConnectedGameServer()) return false;
        if (!packet || size < 5 || (packet[0] != 0xC1 && packet[0] != 0xC3) || packet[2] != head) return false;
        if ((head != 0x40 || !m_config.bAutoAcceptParty) && (head != 0x50 || !m_config.bAutoAcceptGuild)) return false;
        if (packet[3] == 0xFF && packet[4] == 0xFF) return false;
        const BYTE answer[6] = { 0xC1, 6, static_cast<BYTE>(head + 1), 1, packet[3], packet[4] };
        gNetwork.Send(answer, sizeof(answer));
        return true;
    }

    bool CMuHelper::ReceiveStackCapability(const BYTE* packet, size_t size)
    {
        if (!HelperStack::IsCapability(packet, size)) return false;
        m_pickServerReady = true;
        SendPickupOptions();
        return true;
    }

    void CMuHelper::SendPickupOptions() const
    {
        if (!m_pickServerReady || !IsConnectedGameServer() || SceneFlag != 5) return;
        const BYTE packet[6] = {
            0xC1, 6, 0xF3, HelperStack::OptionsCode,
            static_cast<BYTE>(m_active ? 1 : 0),
            static_cast<BYTE>(m_config.bStackPickup ? 1 : 0)
        };
        gNetwork.Send(packet, sizeof(packet));
    }

    void CMuHelper::ItemGetResult(BYTE result)
    {
        if (!m_pickPending || m_item < 0 || m_item >= 1000 || SendGetItem != m_item) return;
        m_pickPending = false;
        if (result == 0xFF && ++m_pickFailures < 3)
        {
            m_lastPick = NowMs();
            return;
        }
        m_itemRetry[m_item] = NowMs();
        m_itemRetryIdentity[m_item] = m_itemIdentity;
        m_pickPending = false;
        m_item = -1;
        m_itemIdentity = 0;
        ClearMovePath();
    }

    bool CMuHelper::ObtainItem(DWORD now)
    {
        if (!Hero) return false;
        CHARACTER* hero = AsCharacter(Hero);
        if (m_pickPending)
        {
            if (SendGetItem == m_item) return true;
            m_pickPending = false;
            m_item = -1;
            ClearMovePath();
        }

        const uintptr_t attrBase = ItemAttribute_Base();
        if (!attrBase) return false;

        int nearest = -1, locked = -1;
        const DWORD playerMoney = PlayerMoney();
        float best = static_cast<float>(m_config.iObtainingRange * m_config.iObtainingRange) + 0.001f;
        for (int i = 0; i < 1000; ++i)
        {
            const ITEM_t* drop = GroundItemAt(i);
            if (!drop || !drop->Object.Live)
            {
                m_itemRetry[i] = 0;
                m_itemRetryIdentity[i] = 0;
                continue;
            }
            const ITEM& item = drop->Item;
            if (item.Type < 0 || item.Type >= kMaxItem) continue;
            const DWORD identity = static_cast<DWORD>(item.Type + 1) |
                (static_cast<DWORD>(TileX(&drop->Object) & 255) << 10) |
                (static_cast<DWORD>(TileY(&drop->Object) & 255) << 18);
            if (m_itemRetry[i] && m_itemRetryIdentity[i] == identity && now - m_itemRetry[i] < 2000) continue;

            const ITEM_ATTRIBUTE* attr = reinterpret_cast<const ITEM_ATTRIBUTE*>(attrBase + static_cast<size_t>(item.Type) * sizeof(ITEM_ATTRIBUTE));
            const int level = GetItemLevel(item.Level);
            const std::string name = ItemDisplayName(item.Type, level);
            const bool wanted = MatchesItem(m_config, item.Type, item.Option1, name);
            const bool space = wanted && CanStoreDrop(item, *attr, playerMoney);
            if (!wanted || !space) continue;

            const float dx = (drop->Object.Position[0] - hero->Object.Position[0]) / kTerrainScale;
            const float dy = (drop->Object.Position[1] - hero->Object.Position[1]) / kTerrainScale;
            const float distance = dx * dx + dy * dy;
            if (i == m_item && identity == m_itemIdentity) locked = i;
            if (distance < best) { best = distance; nearest = i; }
        }
        if (locked >= 0) nearest = locked;
        if (nearest < 0)
        {
            if (m_item >= 0)
            {
                ClearMovePath();
                hero->Movement = 0;
                hero->MovementType = 0;
                hero->PathCurrent = hero->PathSubstep = hero->PathNum = 0;
                if (hero->Object.Type == 390 && IsPlayerWalkAction(hero->Object.CurrentAction))
                    SetPlayerStop(hero);
            }
            m_item = -1; m_itemIdentity = 0;
            return false;
        }

        ITEM_t* drop = GroundItemAt(nearest);
        const DWORD identity = static_cast<DWORD>(drop->Item.Type + 1) |
            (static_cast<DWORD>(TileX(&drop->Object) & 255) << 10) |
            (static_cast<DWORD>(TileY(&drop->Object) & 255) << 18);
        const int px = TileX(hero), py = TileY(hero);
        if (nearest != m_item || identity != m_itemIdentity)
        {
            m_item = nearest; m_itemIdentity = identity; m_itemSince = now;
            m_itemProgressX = px; m_itemProgressY = py;
            m_lastPick = 0; m_pickFailures = 0;
            ClearMovePath();
            TrimActiveWalkPath();
            hero->MovementType = 0;
        }
        if (px != m_itemProgressX || py != m_itemProgressY)
        {
            m_itemProgressX = px; m_itemProgressY = py; m_itemSince = now;
        }

        const BYTE action = hero->Object.CurrentAction;
        const bool player = (hero->Object.Type == 390);
        if (player && IsPlayerAttackAction(action))
        {
            m_itemSince = now;
            return true;
        }

        const auto defer = [&]()
        {
            m_itemRetry[nearest] = now; m_itemRetryIdentity[nearest] = identity;
            m_item = -1; m_itemIdentity = 0;
            ClearMovePath();
            return false;
        };

        const int x = TileX(&drop->Object), y = TileY(&drop->Object);
        TargetX = x; TargetY = y;
        if (px != x || py != y)
        {
            if (now - m_itemSince >= 3000)
            {
                ClearMovePath();
                hero->Movement = 0; hero->MovementType = 0;
                hero->PathCurrent = hero->PathSubstep = hero->PathNum = 0;
                if (player && IsPlayerWalkAction(action))
                    SetPlayerStop(hero);
                return defer();
            }
            if (!MoveTo(x, y, 0.0f)) return defer();
            return true;
        }

        if (hero->Movement || (player && IsPlayerWalkAction(action)))
        {
            ClearMovePath();
            hero->Movement = 0; hero->MovementType = 0;
            hero->PathCurrent = hero->PathSubstep = hero->PathNum = 0;
            SetPlayerStop(hero);
        }
        if (SendGetItem != -1) return true;
        if (m_lastPick && now - m_lastPick < 500) return true;

        m_lastPick = now;
        ItemKey = static_cast<DWORD>(nearest);
        TargetX = x; TargetY = y;
        hero->MovementType = 1;
        Action(reinterpret_cast<intptr_t>(Hero), reinterpret_cast<intptr_t>(&drop->Object));
        hero->MovementType = 0;
        if (SendGetItem == nearest) { m_pickPending = true; return true; }
        if (++m_pickFailures < 3) return true;
        return defer();
    }

    void CMuHelper::RepairEquipments(DWORD now)
    {
        if (!m_config.bRepairItem || now - m_repair < 10000 || !CharacterMachine) return;
        const uintptr_t attrBase = ItemAttribute_Base();
        if (!attrBase) return;
        m_repair = now;
        int slot = -1;
        BYTE* cm = reinterpret_cast<BYTE*>(CharacterMachine);
        for (int i = 0; i < kInventoryWearSize; ++i)
        {
            ITEM* item = AsItem(cm + 536 + sizeof(ITEM) * i);
            if (item->Type < 0 || item->Type >= kMaxItem ||
                item->Type == MakeItemIndex(4, 7) || item->Type == MakeItemIndex(4, 15) ||
                (item->Type >= MakeItemIndex(13, 0) && item->Type <= MakeItemIndex(13, 3)))
                continue;
            ITEM_ATTRIBUTE* attr = reinterpret_cast<ITEM_ATTRIBUTE*>(attrBase + static_cast<size_t>(item->Type) * sizeof(ITEM_ATTRIBUTE));
            const unsigned int maxDur = Item_CalculateMaxDurability(item, attr, GetItemLevel(item->Level));
            if (maxDur > 0 && item->Durability < maxDur / 2) { slot = i; break; }
        }
        if (slot >= 0)
        {
            const BYTE packet[5] = { 0xC1, 5, 0x34, static_cast<BYTE>(slot), 1 };
            gNetwork.Send(packet, sizeof(packet));
        }
    }

    bool CMuHelper::Work(DWORD now)
    {
        if (!Hero) return false;
        CHARACTER* hero = AsCharacter(Hero);

        if (RecoverHealth(now)) return true;
        RepairEquipments(now);
        if (ObtainItem(now)) { m_away = 0; return false; }
        if (m_supportTick && now - m_supportTick < 800) return false;
        if (Buff(now)) return true;

        const int distance = Distance2(TileX(hero), TileY(hero), m_origX, m_origY);
        if (distance <= 2) m_away = 0;
        else if (!m_away) m_away = now;

        int count = 0, attackingCount = 0;
        const int target = GetNearestTarget(count, attackingCount, now);
        if (target < 0 && m_config.bReturnToOriginalPosition && m_away &&
            now - m_away >= static_cast<DWORD>(m_config.iMaxSecondsAway * 1000))
        {
            MoveTo(m_origX, m_origY, 1.0f);
            return false;
        }
        if (target < 0)
        {
            m_target = -1; m_chaseTick = 0;
            ClearMovePath();
            return false;
        }

        const CHARACTER* targetObj = CharAt(target);
        if (!targetObj) return false;

        if (m_target < 0 || m_targetKey != targetObj->Key)
        {
            if (m_separateActive && hero->Movement) StopHelperMovement();
            else TrimActiveWalkPath();
            ClearMovePath();
            m_routeValid = false; m_routeFailed = false; m_separateActive = false; m_separateTries = 0;
            m_target = target;
            m_targetKey = targetObj->Key;
            m_chaseTick = 0;
        }
        m_target = target;

        int chosen = 0;
        if (m_config.bUseCombo)
        {
            for (int n = 0; n < 3; ++n)
            {
                const int i = (m_combo + n) % 3;
                if (FindSkillSlot(m_config.aiSkill[i]) >= 0) { chosen = i; break; }
            }
        }
        else
        {
            for (int i = 1; i < 3; ++i)
            {
                const bool timer = m_config.aiSkillInterval[i] > 0 &&
                    (!m_skillTick[i] || now - m_skillTick[i] >= static_cast<DWORD>(m_config.aiSkillInterval[i] * 1000));
                const int mobCount = (m_config.aiSkillPreCon[i] == 1) ? attackingCount : count;
                const bool mobs = m_config.aiSkillMobs[i] > 0 && mobCount >= m_config.aiSkillMobs[i];
                const bool always = (!m_config.aiSkillInterval[i] && !m_config.aiSkillMobs[i]);
                if (m_config.aiSkill[i] && (timer || mobs || always) &&
                    FindSkillSlot(m_config.aiSkill[i]) >= 0)
                {
                    chosen = i;
                    break;
                }
            }
        }

        int skill = m_config.aiSkill[chosen];
        if ((m_chaseTick || m_separateActive) && m_chaseSkill && FindSkillSlot(m_chaseSkill) >= 0)
        {
            skill = m_chaseSkill;
            for (int i = 0; i < 3; ++i)
            {
                if (m_config.aiSkill[i] == skill) { chosen = i; break; }
            }
        }

        if (Cast(skill, target))
        {
            m_skillTick[chosen] = now;
            if (m_config.bUseCombo) m_combo = (chosen + 1) % 3;
            return true;
        }
        return false;
    }
}
