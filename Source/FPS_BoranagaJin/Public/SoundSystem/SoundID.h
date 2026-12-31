#pragma once

#include "CoreMinimal.h"
#include "SoundID.generated.h"

UENUM(BlueprintType)
enum class ESoundID : uint8
{
    None,

    // Player
    Player_Footstep,
    Player_Jump,
    Player_Land,
    Player_Hurt,
    Player_Death,

    // Weapon
    Weapon_Rifle_Fire,
    Weapon_Rifle_Reload,
    Weapon_Rifle_Empty,
    Weapon_Shotgun_Fire,
    Weapon_Shotgun_Reload,

    // Throwable
    Grenade_Pin,
    Grenade_Throw,
    Grenade_Explosion,

    // Item
    Item_Pickup,
    Item_Drop,
    Item_Use,

    // Enemy
    Enemy_Hurt,
    Enemy_Death,
    Enemy_Footstep,
    Enemy_Alert,

    Enemy_Idle,
    Enemy_Patrol,
    Enemy_Investigate,
    Enemy_TraceBlood,
    Enemy_Chase,
    Enemy_Attack,
    Enemy_Flee,
    Enemy_Hide,
    Enemy_Recover,
    Enemy_Dead,


    // Environment
    Door_Open,
    Door_Close,
    Light_Break,
    Generator_Start,
    Generator_Stop,
    Explosion,

    // UI
    UI_Click,
    UI_Hover,
    UI_Open,
    UI_Close,

    // Music
    BGM_MainMenu,
    BGM_Gameplay,
    BGM_Combat,

    // Extended UI feedback (append only: keep serialized IDs stable).
    UI_Confirm,
    UI_Error,
    UI_DragStart,
    UI_DropSuccess,
    UI_TabChange,

    // Player voice, one ID for each half of a breath (append only).
    Player_Breath_Light_In,
    Player_Breath_Light_Out,
    Player_Breath_Medium_In,
    Player_Breath_Medium_Out,
    Player_Breath_Heavy_In,
    Player_Breath_Heavy_Out,
    Player_Breath_Injured_In,
    Player_Breath_Injured_Out,
    Player_Breath_Mask_In,
    Player_Breath_Mask_Out,
    Player_Cough,
    Player_Gasp,

    // Player heart, one ID for each pace (append only).
    Player_Heartbeat_Slow,
    Player_Heartbeat_Medium,
    Player_Heartbeat_Fast,

    // Climbing a ladder: a hand on a rung, a foot on a rung, letting go (append only).
    Ladder_Grab,
    Ladder_Step,
    Ladder_Release,

    // Night vision goggles, heard by the player only (append only).
    NightVision_On,
    NightVision_Off,
    NightVision_Empty,

    // Shivering breath of a player who is freezing (append only).
    Player_Breath_Cold_In,
    Player_Breath_Cold_Out,

    // Breath of an Enemy, one ID for each half of a breath (append only).
    Enemy_Breath_Light_In,
    Enemy_Breath_Light_Out,
    Enemy_Breath_Medium_In,
    Enemy_Breath_Medium_Out,
    Enemy_Breath_Heavy_In,
    Enemy_Breath_Heavy_Out,
    Enemy_Breath_Injured_In,
    Enemy_Breath_Injured_Out,

    // Special movement of an Enemy: a hand or foot on a wall or ceiling, one in a vent, the grate of a vent falling off,
    // the warning before it lets go of the ceiling (append only).
    Enemy_Climb,
    Enemy_VentCrawl,
    Enemy_VentCover,
    Enemy_CeilingDrop
};