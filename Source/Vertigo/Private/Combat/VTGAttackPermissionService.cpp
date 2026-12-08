#include "Combat/VTGAttackPermissionService.h"

#include "AIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Enum.h"
#include "Combat/VTGAttackDirector.h"

UVTGAttackPermissionService::UVTGAttackPermissionService()
{
	NodeName = TEXT("VTG Attack Permission");
	// Often enough to feel responsive, rare enough that a crowd of enemies costs nothing: the
	// director's answer only changes when someone starts or finishes an attack.
	Interval = .2f;
	RandomDeviation = .05f;
	bNotifyTick = true;
	CanAttackKey.AddBoolFilter(this, GET_MEMBER_NAME_CHECKED(UVTGAttackPermissionService, CanAttackKey));
	RefusalKey.AddEnumFilter(this, GET_MEMBER_NAME_CHECKED(UVTGAttackPermissionService, RefusalKey),
	                         StaticEnum<EVTGAttackRefusal>());
}

void UVTGAttackPermissionService::InitializeFromAsset(UBehaviorTree& Asset)
{
	Super::InitializeFromAsset(Asset);
	if (UBlackboardData* Blackboard = GetBlackboardAsset())
	{
		CanAttackKey.ResolveSelectedKey(*Blackboard);
		RefusalKey.ResolveSelectedKey(*Blackboard);
	}
}

void UVTGAttackPermissionService::TickNode(UBehaviorTreeComponent& Owner, uint8* Memory, float DeltaSeconds)
{
	Super::TickNode(Owner, Memory, DeltaSeconds);
	AAIController* Controller = Owner.GetAIOwner();
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	UBlackboardComponent* Blackboard = Owner.GetBlackboardComponent();
	if (!Pawn || !Blackboard)
	{
		return;
	}
	UVTGAttackDirector* Director = Pawn->GetWorld() ? Pawn->GetWorld()->GetSubsystem<UVTGAttackDirector>() : nullptr;
	if (!Director)
	{
		// No director means no rule: report that everything is allowed rather than freezing the tree.
		Blackboard->SetValueAsBool(CanAttackKey.SelectedKeyName, true);
		return;
	}
	// Asking is what grants the turn, so by default this only looks: holding already counts as a
	// yes, and anything else is reported without taking anything.
	const EVTGAttackRefusal Why = bClaimTurnWhenAllowed
	                                  ? Director->AskToAttack(Pawn)
	                                  : (Director->HoldsPermission(Pawn) ? EVTGAttackRefusal::AlreadyHolding
	                                                                     : Director->AskToAttack(Pawn));
	const bool bAllowed = Why == EVTGAttackRefusal::Allowed || Why == EVTGAttackRefusal::AlreadyHolding;
	// Looking must not leave a turn claimed: give straight back what the question took.
	if (!bClaimTurnWhenAllowed && Why == EVTGAttackRefusal::Allowed)
	{
		Director->FinishedAttacking(Pawn);
	}
	Blackboard->SetValueAsBool(CanAttackKey.SelectedKeyName, bAllowed);
	if (RefusalKey.SelectedKeyName != NAME_None)
	{
		Blackboard->SetValueAsEnum(RefusalKey.SelectedKeyName, uint8(Why));
	}
}

FString UVTGAttackPermissionService::GetStaticDescription() const
{
	return FString::Printf(TEXT("%s -> %s, reason -> %s"),
	                       bClaimTurnWhenAllowed ? TEXT("Claim a turn") : TEXT("Ask whether a turn is free"),
	                       *CanAttackKey.SelectedKeyName.ToString(), *RefusalKey.SelectedKeyName.ToString());
}
