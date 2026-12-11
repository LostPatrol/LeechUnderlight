// Declare the authoring commandlet and the stock Shipping reflection names.
#pragma once

#include "Commandlets/Commandlet.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Pawn.h"
#include "LeechAuthor.generated.h"

UCLASS(BlueprintType)
class ACaveLeech : public APawn
{
    GENERATED_BODY()
};

UCLASS(Abstract, BlueprintType)
class UHealthComponentBase : public UActorComponent
{
    GENERATED_BODY()

public:
    // Shipping resolves the original component function.
    UFUNCTION(BlueprintPure)
    bool IsAlive() const { return true; }
};

UCLASS()
class ULeechAuthorCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    // Generate the two Blueprints or filter their cooked asset registry.
    int32 Main(const FString& Params) override;
};
