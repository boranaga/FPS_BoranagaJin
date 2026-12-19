#pragma once

#include "CoreMinimal.h"

/** 키 설정 화면의 한 줄. 한 줄이 여러 매핑을 함께 바꿀 수 있다(사격 = 단발, 점사, 연사, 차지...). */
struct FGameKeyBindingRow
{
	FName Id;
	FText Category;
	FText Label;
	/** IMC의 각 매핑에 지정한 Player Mappable Key Settings 이름 */
	TArray<FName> MappingNames;
};

namespace GameKeyBindings
{
	FPS_BORANAGAJIN_API const TArray<FGameKeyBindingRow>& GetRows();
	FPS_BORANAGAJIN_API const FGameKeyBindingRow* FindRow(FName Id);
	/** 키보드와 마우스 버튼만 허용한다. 휠, 축, 게임패드, Esc는 지정할 수 없다. */
	FPS_BORANAGAJIN_API bool IsBindableKey(const FKey& Key);
	FPS_BORANAGAJIN_API FText GetKeyText(const FKey& Key);
}
