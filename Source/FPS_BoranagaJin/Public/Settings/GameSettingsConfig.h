#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GameSettingsConfig.generated.h"

class UInputMappingContext;
class USoundClass;
class USoundMix;

/** 설정 시스템이 쓰는 에셋 연결. 프로젝트 세팅 > Game > Player Settings System */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Player Settings System"))
class FPS_BORANAGAJIN_API UGameSettingsConfig : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundMix> UserSoundMix;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> MasterClass;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> SFXClass;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> EnemyClass;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> AmbienceClass;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> UIClass;
	UPROPERTY(Config, EditAnywhere, Category = "Audio")
	TSoftObjectPtr<USoundClass> MusicClass;

	/** 키 설정 화면에 나올 매핑이 들어 있는 IMC. 무기를 들기 전에도 등록되어야 한다. */
	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TArray<TSoftObjectPtr<UInputMappingContext>> RemappableContexts;
};
