#pragma once

#include "ui/helper/MuHelperData.h"
#include "platform/IInput.h"
#include "platform/PlatformHeaders.h"
#include <string>

class CNewUIMuHelper
{
public:
    CNewUIMuHelper();
    void Toggle();
    void Close();
    bool IsOpen() const { return m_open; }
    bool IsEditing() const { return m_open && (m_extraFocus != 0 || m_delayFocus != 0); }
    void Render();
    void RenderRangePreview();
    bool UpdateMouse();
    bool HandleInputEvent(const Platform::InputEvent& ev);
    void LoadImages();
    bool CloseChild();
    void StartStop();
    bool SaveDraft();

private:
    void Layout(bool input);
    bool Button(int x, int y, int width, const char* text, bool input, bool selected = false);
    void Text(int x, int y, const char* text);
    void Check(int x, int y, const char* label, bool& value, bool input);
    bool Radio(int x, int y, const char* label, bool selected, bool input, int hitWidth = 14);
    void Number(int x, int y, const char* label, int& value, int low, int high, int step, bool input, int width = 166);
    void Skill(int x, int y, int index, bool buff, bool input);
    void Popup(bool input);
    void Frame(int x, int y);
    bool AddExtraItems();
    void CommitDelayInput();
    void EnablePickupList();

    std::string m_extraInput;
    int m_extraSelected;
    int m_extraPage;
    int m_delayFocus;
    int m_delayOriginal;
    std::string m_delayInput;
    std::string m_skillTooltip;
    int m_skillTooltipX, m_skillTooltipY;
    bool m_open;
    int m_tab;
    int m_extraFocus;
    MUHelper::ConfigData m_draft;
    int m_picker;
    int m_pickerPage;
    bool m_pickerBuff;
    int m_settings;
    bool m_imagesAttempted;
    bool m_skinLoaded;
    bool m_helperButtonsLoaded;
    bool m_rangeSkinLoaded;
    DWORD m_rangePreviewTick;
};

extern CNewUIMuHelper g_MuHelperUI;
