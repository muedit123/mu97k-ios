#pragma once
#include "globals.h"

namespace MUHelper
{
    inline bool IsQuestPanelOpen()
    {
        return g_csQuest != 0 && *(const BYTE*)(static_cast<uintptr_t>(g_csQuest) + 0x1C87F) != 0;
    }

    inline bool HasBlockingWindow()
    {
        return InventoryOpened || CharacterOpened || GuildOpened || PartyOpened ||
            ShopOpened || WarehouseOpened || ChaosMixOpened || TradeOpened ||
            (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3) ||
            GuildCreatorOpened || EventWindowOpened ||
            ServerDivisionOpened || IsQuestPanelOpen() || ErrorMessage != 0;
    }

    inline bool HasBlockingActivity()
    {
        return ShopOpened || WarehouseOpened || ChaosMixOpened ||
            TradeOpened || (GoldenArcherOpenType != 0 && GoldenArcherOpenType != 3) ||
            GuildCreatorOpened || EventWindowOpened ||
            ServerDivisionOpened || IsQuestPanelOpen() || ErrorMessage != 0;
    }
}
