#pragma once

#include "CoreMinimal.h"
#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BehaviorTreeTypes.h"
#include "VTGAttackPermissionService.generated.h"

/**
 * Puts the attack director's answer on the blackboard, so a behaviour tree can act on it.
 *
 * The director decides who may swing; it does not move anybody. This is the piece that lets the
 * tree do something sensible with a refusal instead of standing still - close in when it is simply
 * not this enemy's turn, circle when the gap has not run, work its way into view when it is off
 * screen, hold position while the player is still reeling.
 *
 * Drop it on the combat branch of a behaviour tree and point the two keys at a bool and an enum.
 * Nothing here moves anything either: the tree does, which is where movement belongs.
 */
UCLASS(meta = (DisplayName = "VTG Attack Permission"))
class VERTIGO_API UVTGAttackPermissionService : public UBTService
{
	GENERATED_BODY()

public:
	UVTGAttackPermissionService();

	/** Set to true only when this pawn may start an attack right now. */
	UPROPERTY(EditAnywhere, Category = "Blackboard") FBlackboardKeySelector CanAttackKey;
	/** Set to the reason, as EVTGAttackRefusal, so the tree can branch on which refusal it was. */
	UPROPERTY(EditAnywhere, Category = "Blackboard") FBlackboardKeySelector RefusalKey;
	/**
	 * Off by default: this service only reports. Turning it on makes it take the turn as well, for
	 * a tree that attacks immediately after checking - at the cost of having to hand it back even
	 * on the paths that end up not attacking.
	 */
	UPROPERTY(EditAnywhere, Category = "Blackboard") bool bClaimTurnWhenAllowed = false;

protected:
	virtual void TickNode(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds) override;
	virtual void InitializeFromAsset(UBehaviorTree& Asset) override;
	virtual FString GetStaticDescription() const override;
};
