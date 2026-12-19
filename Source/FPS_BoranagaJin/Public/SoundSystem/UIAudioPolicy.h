#pragma once

#include "SoundSystem/SoundID.h"

/** Pure local-player policy, separate from engine audio and gameplay time. */
struct FUIAudioPolicy
{
    static constexpr double HoverIntervalSeconds = 0.08;

    static bool IsUISound(ESoundID ID)
    {
        switch (ID)
        {
        case ESoundID::UI_Hover:
        case ESoundID::UI_Click:
        case ESoundID::UI_Open:
        case ESoundID::UI_Close:
        case ESoundID::UI_Confirm:
        case ESoundID::UI_Error:
        case ESoundID::UI_DragStart:
        case ESoundID::UI_DropSuccess:
        case ESoundID::UI_TabChange:
            return true;
        default:
            return false;
        }
    }

    static bool CanSubmit(ESoundID ID, bool bSilent, double Now, double LastHover)
    {
        if (bSilent || !IsUISound(ID)) return false;
        return ID != ESoundID::UI_Hover || LastHover < 0.0 || Now - LastHover >= HoverIntervalSeconds;
    }
};
