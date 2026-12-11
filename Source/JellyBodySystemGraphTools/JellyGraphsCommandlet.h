#pragma once

#include "Commandlets/Commandlet.h"
#include "JellyGraphsCommandlet.generated.h"

UCLASS()
class UJellyGraphsCommandlet : public UCommandlet
{
    GENERATED_BODY()

public:
    UJellyGraphsCommandlet();
    virtual int32 Main(const FString& Params) override;
};
