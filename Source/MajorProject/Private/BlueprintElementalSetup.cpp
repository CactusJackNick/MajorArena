#if WITH_EDITOR

#include "Editor.h"
#include "EdGraphNode_Comment.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "K2Node_CallFunction.h"
#include "K2Node_ComponentBoundEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_MacroInstance.h"
#include "K2Node_Self.h"
#include "K2Node_SpawnActorFromClass.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"

namespace
{
	using Schema = UEdGraphSchema_K2;

	FEdGraphPinType Type(FName Category, UObject* Object = nullptr, FName SubCategory = NAME_None)
	{
		FEdGraphPinType Pin;
		Pin.PinCategory = Category;
		Pin.PinSubCategoryObject = Object;
		Pin.PinSubCategory = SubCategory;
		return Pin;
	}

	const FEdGraphPinType NumericPin = Type(Schema::PC_Real, nullptr, Schema::PC_Double);
	const FEdGraphPinType Integer = Type(Schema::PC_Int);
	const FEdGraphPinType Boolean = Type(Schema::PC_Boolean);

	void AddVariable(UBlueprint& BP, FName Name, const FEdGraphPinType& PinType, const TCHAR* Default, const TCHAR* Category, bool bEditable = false)
	{
		check(FBlueprintEditorUtils::AddMemberVariable(&BP, Name, PinType, Default));
		FBPVariableDescription& Variable = BP.NewVariables.Last();
		Variable.Category = FText::FromString(Category);
		if (bEditable)
		{
			Variable.PropertyFlags &= ~CPF_DisableEditOnInstance;
			Variable.PropertyFlags |= CPF_Edit;
		}
	}

	struct FGraph
	{
		UEdGraph& Graph;
		const Schema& K2 = *GetDefault<Schema>();
		bool bFailed = false;

		template<typename T, typename F>
		T* Add(int32 X, int32 Y, F Setup)
		{
			FGraphNodeCreator<T> Creator(Graph);
			T* Node = Creator.CreateNode();
			Node->NodePosX = X;
			Node->NodePosY = Y;
			Setup(*Node);
			Creator.Finalize();
			return Node;
		}

		template<typename T>
		T* Add(int32 X, int32 Y)
		{
			return Add<T>(X, Y, [](T&) {});
		}

		UEdGraphNode* Find(FName Name) const
		{
			return FindObjectChecked<UEdGraphNode>(&Graph, *Name.ToString());
		}

		UK2Node_CallFunction* Call(UClass* Class, FName Function, int32 X, int32 Y)
		{
			auto* Fn = Class->FindFunctionByName(Function);
			checkf(Fn, TEXT("Missing %s.%s"), *Class->GetName(), *Function.ToString());
			return Add<UK2Node_CallFunction>(X, Y, [Fn](auto& Node) { Node.SetFromFunction(Fn); });
		}

		UK2Node_CallFunction* Math(FName Function, int32 X, int32 Y)
		{
			return Call(UKismetMathLibrary::StaticClass(), Function, X, Y);
		}

		UK2Node_VariableGet* Get(FName Variable, int32 X, int32 Y, UClass* External = nullptr)
		{
			return Add<UK2Node_VariableGet>(X, Y, [&](auto& Node)
			{
				if (External) Node.VariableReference.SetExternalMember(Variable, External);
				else Node.VariableReference.SetSelfMember(Variable);
			});
		}

		UK2Node_VariableSet* Set(FName Variable, int32 X, int32 Y)
		{
			return Add<UK2Node_VariableSet>(X, Y, [&](auto& Node) { Node.VariableReference.SetSelfMember(Variable); });
		}

		void Link(UEdGraphPin* A, UEdGraphPin* B)
		{
			if (!A || !B || !K2.TryCreateConnection(A, B))
			{
				bFailed = true;
				UE_LOG(LogTemp, Error, TEXT("BlueprintElemental link %s -> %s"),
					A ? *(A->GetOwningNode()->GetName() + TEXT(".") + A->PinName.ToString()) : TEXT("missing"),
					B ? *(B->GetOwningNode()->GetName() + TEXT(".") + B->PinName.ToString()) : TEXT("missing"));
			}
		}

		void Link(UEdGraphNode* A, FName Out, UEdGraphNode* B, FName In)
		{
			Link(A->FindPin(Out), B->FindPin(In));
		}

		void Exec(UEdGraphNode* A, UEdGraphNode* B, FName Out = TEXT("then"))
		{
			Link(A, Out, B, TEXT("execute"));
		}

		void Value(UEdGraphNode* Node, FName Name, const FString& Value) const
		{
			K2.TrySetDefaultValue(*Node->FindPinChecked(Name), Value);
		}

		void Object(UEdGraphNode* Node, FName Name, UObject* Value) const
		{
			K2.TrySetDefaultObject(*Node->FindPinChecked(Name), Value);
		}

		UK2Node_CustomEvent* Event(FName Name, int32 X, int32 Y)
		{
			return Add<UK2Node_CustomEvent>(X, Y, [&](auto& Node) { Node.CustomFunctionName = Name; });
		}

		void Comment(const TCHAR* Label, int32 X, int32 Y, int32 Width, int32 Height)
		{
			Add<UEdGraphNode_Comment>(X, Y, [&](auto& Node)
			{
				Node.NodeWidth = Width;
				Node.NodeHeight = Height;
				Node.OnRenameNode(Label);
			});
		}
	};

	bool Compile(UBlueprint& BP)
	{
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(&BP);
		FKismetEditorUtilities::CompileBlueprint(&BP);
		return BP.Status != BS_Error;
	}

	bool Save(UObject& Asset)
	{
		UPackage* Package = Asset.GetOutermost();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), TEXT(".uasset"));
		return UPackage::SavePackage(Package, &Asset, *Filename, Args);
	}

	int32 EndOfGraph(const UEdGraph& Graph)
	{
		int32 Bottom = 0;
		for (const UEdGraphNode* Node : Graph.Nodes)
		{
			Bottom = FMath::Max(Bottom, Node->NodePosY + (Node->IsA<UEdGraphNode_Comment>() ? Node->NodeHeight : 200));
		}
		return Bottom + 350;
	}

	UParticleSystem* LoadEffect(const TCHAR* Path)
	{
		auto* Effect = LoadObject<UParticleSystem>(nullptr, Path);
		check(Effect);
		return Effect;
	}
	struct FStatusNames
	{
		FName Start;
		FName Tick;
		FName Stop;
		FName Count;
		FName Damage;
		FName FX;
	};

	const FStatusNames Burn{TEXT("ApplyBurn"), TEXT("TickBurn"), TEXT("ClearBurn"), TEXT("BurnTicks"), TEXT("BurnDamage"), TEXT("BurnFX")};
	const FStatusNames Poison{TEXT("ApplyPoison"), TEXT("TickPoison"), TEXT("ClearPoison"), TEXT("PoisonTicks"), TEXT("PoisonDamage"), TEXT("PoisonFX")};
	const FName AttackScale(TEXT("PoisonAttackMultiplier"));

	bool WireStatus(UBlueprint& Enemy, FGraph& G, const FStatusNames& Names, int32 Y, bool bPoison)
	{
		auto* Start = G.Event(Names.Start, 0, Y);
		Start->CreateUserDefinedPin(TEXT("DamagePerTick"), NumericPin, EGPD_Output);
		Start->CreateUserDefinedPin(TEXT("TickCount"), Integer, EGPD_Output);
		Start->CreateUserDefinedPin(TEXT("Interval"), NumericPin, EGPD_Output);
		if (bPoison) Start->CreateUserDefinedPin(TEXT("AttackReduction"), NumericPin, EGPD_Output);
		auto* Tick = G.Event(Names.Tick, 0, Y + 485);
		auto* Stop = G.Event(Names.Stop, 0, Y + 960);
		if (!Compile(Enemy)) return false;

		auto* SetDamage = G.Set(Names.Damage, 240, Y);
		auto* SetCount = G.Set(Names.Count, 455, Y);
		G.Exec(Start, SetDamage);
		G.Link(Start, TEXT("DamagePerTick"), SetDamage, Names.Damage);
		G.Exec(SetDamage, SetCount);
		G.Link(Start, TEXT("TickCount"), SetCount, Names.Count);
		UEdGraphNode* AfterSettings = SetCount;
		if (bPoison)
		{
			auto* Multiplier = G.Math(TEXT("Subtract_DoubleDouble"), 480, Y + 200);
			G.Value(Multiplier, TEXT("A"), TEXT("1.0"));
			G.Link(Start, TEXT("AttackReduction"), Multiplier, TEXT("B"));
			auto* SetMultiplier = G.Set(AttackScale, 680, Y);
			G.Link(Multiplier, TEXT("ReturnValue"), SetMultiplier, AttackScale);
			G.Exec(SetCount, SetMultiplier);
			AfterSettings = SetMultiplier;
		}

		auto* FXRef = G.Get(Names.FX, 800, Y + 125);
		auto* FXExists = G.Call(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), 1000, Y + 125);
		auto* FXBranch = G.Add<UK2Node_IfThenElse>(940, Y);
		G.Link(FXRef, Names.FX, FXExists, TEXT("Object"));
		G.Link(FXExists, TEXT("ReturnValue"), FXBranch, TEXT("Condition"));
		G.Exec(AfterSettings, FXBranch);
		auto* Attach = G.Call(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAttached"), 1180, Y + 95);
		auto* Mesh = G.Get(TEXT("Mesh"), 940, Y + 240);
		G.Link(Mesh, TEXT("Mesh"), Attach, TEXT("AttachToComponent"));
		G.Object(Attach, TEXT("EmitterTemplate"), bPoison
			? LoadEffect(TEXT("/Game/FX/P_PoisonSmoke.P_PoisonSmoke"))
			: LoadEffect(TEXT("/Game/StarterContent/Particles/P_Fire.P_Fire")));
		G.Value(Attach, TEXT("Location"), bPoison ? TEXT("0,0,75") : TEXT("0,0,55"));
		G.Value(Attach, TEXT("Scale"), bPoison ? TEXT("0.85,0.85,0.85") : TEXT("1.65,1.65,1.65"));
		auto* StoreFX = G.Set(Names.FX, 1460, Y + 95);
		G.Exec(FXBranch, Attach, TEXT("else"));
		G.Exec(Attach, StoreFX);
		G.Link(Attach, TEXT("ReturnValue"), StoreFX, Names.FX);
		auto* Timer = G.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_SetTimer"), 1730, Y);
		G.Value(Timer, TEXT("FunctionName"), Names.Tick.ToString());
		G.Value(Timer, TEXT("bLooping"), TEXT("true"));
		G.Link(Start, TEXT("Interval"), Timer, TEXT("Time"));
		G.Exec(FXBranch, Timer);
		G.Exec(StoreFX, Timer);

		auto* Alive = G.Call(AActor::StaticClass(), TEXT("GetActorEnableCollision"), 5, Y + 610);
		auto* AliveBranch = G.Add<UK2Node_IfThenElse>(255, Y + 485);
		G.Exec(Tick, AliveBranch);
		G.Link(Alive, TEXT("ReturnValue"), AliveBranch, TEXT("Condition"));
		auto* DealDamage = G.Call(Enemy.GeneratedClass, TEXT("EditHealth"), 520, Y + 485);
		auto* StoredDamage = G.Get(Names.Damage, 245, Y + 650);
		auto* Negative = G.Math(TEXT("Subtract_DoubleDouble"), 450, Y + 650);
		G.Value(Negative, TEXT("A"), TEXT("0.0"));
		G.Link(StoredDamage, Names.Damage, Negative, TEXT("B"));
		G.Link(Negative, TEXT("ReturnValue"), DealDamage, TEXT("Amount"));
		G.Exec(AliveBranch, DealDamage);

		auto* StoredCount = G.Get(Names.Count, 690, Y + 640);
		auto* Decrement = G.Math(TEXT("Subtract_IntInt"), 900, Y + 640);
		G.Value(Decrement, TEXT("B"), TEXT("1"));
		G.Link(StoredCount, Names.Count, Decrement, TEXT("A"));
		auto* StoreCount = G.Set(Names.Count, 795, Y + 485);
		G.Exec(DealDamage, StoreCount);
		G.Link(Decrement, TEXT("ReturnValue"), StoreCount, Names.Count);
		auto* IsFinished = G.Math(TEXT("LessEqual_IntInt"), 1110, Y + 640);
		G.Value(IsFinished, TEXT("B"), TEXT("0"));
		G.Link(StoreCount, TEXT("Output_Get"), IsFinished, TEXT("A"));
		auto* Finished = G.Add<UK2Node_IfThenElse>(1120, Y + 485);
		G.Exec(StoreCount, Finished);
		G.Link(IsFinished, TEXT("ReturnValue"), Finished, TEXT("Condition"));
		auto* Clear = G.Call(Enemy.GeneratedClass, Names.Stop, 1410, Y + 485);
		G.Exec(Finished, Clear);
		G.Exec(AliveBranch, Clear, TEXT("else"));

		auto* ClearTimer = G.Call(UKismetSystemLibrary::StaticClass(), TEXT("K2_ClearTimer"), 240, Y + 960);
		G.Value(ClearTimer, TEXT("FunctionName"), Names.Tick.ToString());
		G.Exec(Stop, ClearTimer);
		UEdGraphNode* AfterClear = ClearTimer;
		if (bPoison)
		{
			auto* Restore = G.Set(AttackScale, 490, Y + 960);
			G.Value(Restore, AttackScale, TEXT("1.0"));
			G.Exec(ClearTimer, Restore);
			AfterClear = Restore;
		}
		auto* ClearFX = G.Get(Names.FX, 490, Y + 1090);
		auto* ClearValid = G.Call(UKismetSystemLibrary::StaticClass(), TEXT("IsValid"), 700, Y + 1090);
		G.Link(ClearFX, Names.FX, ClearValid, TEXT("Object"));
		auto* ClearBranch = G.Add<UK2Node_IfThenElse>(730, Y + 960);
		G.Exec(AfterClear, ClearBranch);
		G.Link(ClearValid, TEXT("ReturnValue"), ClearBranch, TEXT("Condition"));
		auto* Fade = G.Call(UActorComponent::StaticClass(), TEXT("Deactivate"), 980, Y + 960);
		G.Link(ClearFX, Names.FX, Fade, TEXT("self"));
		G.Exec(ClearBranch, Fade);
		auto* ResetFX = G.Set(Names.FX, 1230, Y + 960);
		G.Exec(Fade, ResetFX);
		G.Comment(bPoison ? TEXT("Poison - attached smoke, damage ticks and attack reduction")
			: TEXT("Burn - attached fire and damage ticks"), -50, Y - 90, 2115, 1350);
		return !G.bFailed;
	}

	bool EditEnemy(UBlueprint& Enemy)
	{
		FGraph G{*Enemy.UbergraphPages[0]};
		FBlueprintEditorUtils::RemoveNode(&Enemy, G.Find(TEXT("K2Node_Event_1")));
		FBlueprintEditorUtils::RemoveNode(&Enemy, G.Find(TEXT("K2Node_CallFunction_14")));
		AddVariable(Enemy, AttackScale, NumericPin, TEXT("1.0"), TEXT("Poison"));
		for (const auto* Names : {&Burn, &Poison})
		{
			const TCHAR* Category = Names == &Burn ? TEXT("Burn") : TEXT("Poison");
			AddVariable(Enemy, Names->Count, Integer, TEXT("0"), Category);
			AddVariable(Enemy, Names->Damage, NumericPin, TEXT("0.0"), Category);
			AddVariable(Enemy, Names->FX, Type(Schema::PC_Object, UParticleSystemComponent::StaticClass()), TEXT(""), Category);
		}

		const int32 Y = EndOfGraph(G.Graph);
		return WireStatus(Enemy, G, Burn, Y, false) && WireStatus(Enemy, G, Poison, Y + 1450, true)
			&& Compile(Enemy);
	}
	USCS_Node* AddComponent(UBlueprint& BP, UClass* Class, FName Name, USCS_Node* Parent = nullptr)
	{
		auto* SCS = BP.SimpleConstructionScript.Get();
		auto* Node = SCS->CreateNode(Class, Name);
		if (Parent) Parent->AddChildNode(Node);
		else SCS->AddNode(Node);
		return Node;
	}

	void SetupArrowComponents(UBlueprint& Arrow, const UStaticMeshComponent& Source, bool bPoison)
	{
		USCS_Node* DefaultRoot = Arrow.SimpleConstructionScript->GetDefaultSceneRootNode();
		auto* CollisionNode = AddComponent(Arrow, USphereComponent::StaticClass(), TEXT("ImpactCollision"));
		if (DefaultRoot && Arrow.SimpleConstructionScript->GetRootNodes().Contains(DefaultRoot))
		{
			Arrow.SimpleConstructionScript->RemoveNode(DefaultRoot);
		}
		auto* Collision = CastChecked<USphereComponent>(CollisionNode->ComponentTemplate);
		Collision->InitSphereRadius(8.f);
		Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Collision->SetCollisionObjectType(ECC_WorldDynamic);
		Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
		Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
		Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
		Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		Collision->SetGenerateOverlapEvents(true);

		auto* Mesh = CastChecked<UStaticMeshComponent>(AddComponent(Arrow, UStaticMeshComponent::StaticClass(),
			TEXT("ShaftMesh"), CollisionNode)->ComponentTemplate);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetStaticMesh(Source.GetStaticMesh());
		Mesh->SetRelativeTransform(Source.GetRelativeTransform());

		auto* Trail = CastChecked<UNiagaraComponent>(AddComponent(Arrow, UNiagaraComponent::StaticClass(),
			TEXT("NiagaraTrail"), CollisionNode)->ComponentTemplate);
		Trail->SetAsset(LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/FX/NS_ArrowTrail.NS_ArrowTrail")));

		auto* FlightFX = CastChecked<UParticleSystemComponent>(AddComponent(Arrow, UParticleSystemComponent::StaticClass(),
			TEXT("ElementTrail"), CollisionNode)->ComponentTemplate);
		FlightFX->SetTemplate(bPoison ? LoadEffect(TEXT("/Game/FX/P_PoisonSmoke.P_PoisonSmoke"))
			: LoadEffect(TEXT("/Game/StarterContent/Particles/P_Fire.P_Fire")));
		FlightFX->SetRelativeScale3D(FVector(bPoison ? 0.30f : 0.55f));

		auto* Movement = CastChecked<UProjectileMovementComponent>(AddComponent(Arrow, UProjectileMovementComponent::StaticClass(),
			TEXT("ArrowFlight"))->ComponentTemplate);
		Movement->Velocity = FVector::ForwardVector;
		Movement->InitialSpeed = 3000.f;
		Movement->MaxSpeed = 0.f;
		Movement->ProjectileGravityScale = 0.65f;
		Movement->bRotationFollowsVelocity = true;
		Movement->bForceSubStepping = true;
	}

	UK2Node_ComponentBoundEvent* Bind(FGraph& G, UBlueprint& BP, FName Component, UClass* ComponentClass, FName Delegate, int32 X, int32 Y)
	{
		auto* Property = FindFProperty<FObjectProperty>(BP.GeneratedClass, Component);
		auto* Signature = FindFProperty<FMulticastDelegateProperty>(ComponentClass, Delegate);
		check(Property && Signature);
		return G.Add<UK2Node_ComponentBoundEvent>(X, Y, [&](auto& Node)
		{
			Node.InitializeComponentBoundEventParams(Property, Signature);
		});
	}

	UK2Node_DynamicCast* CastEnemy(FGraph& G, UBlueprint& Enemy, int32 X, int32 Y)
	{
		return G.Add<UK2Node_DynamicCast>(X, Y, [&](auto& Node) { Node.TargetType = Enemy.GeneratedClass; });
	}

	void WireArrowStatus(FGraph& G, UBlueprint& Enemy, bool bPoison, UEdGraphPin* Target, UEdGraphNode* After, int32 X, int32 Y)
	{
		auto* Status = G.Call(Enemy.GeneratedClass, bPoison ? Poison.Start : Burn.Start, X, Y);
		G.Exec(After, Status);
		G.Link(Target, Status->FindPin(TEXT("self")));
		auto* Damage = G.Get(TEXT("StatusDamagePerTick"), X - 290, Y + 160);
		auto* Count = G.Get(TEXT("StatusTickCount"), X - 290, Y + 215);
		auto* Interval = G.Get(TEXT("StatusTickInterval"), X - 290, Y + 270);
		G.Link(Damage, TEXT("StatusDamagePerTick"), Status, TEXT("DamagePerTick"));
		G.Link(Count, TEXT("StatusTickCount"), Status, TEXT("TickCount"));
		G.Link(Interval, TEXT("StatusTickInterval"), Status, TEXT("Interval"));
		if (bPoison)
		{
			auto* Reduction = G.Get(TEXT("AttackReduction"), X - 290, Y + 325);
			G.Link(Reduction, TEXT("AttackReduction"), Status, TEXT("AttackReduction"));
			auto* Destroy = G.Call(AActor::StaticClass(), TEXT("K2_DestroyActor"), X + 345, Y);
			G.Exec(Status, Destroy);
			G.Exec(After, Destroy, TEXT("CastFailed"));
		}
	}

	bool EditArrow(UBlueprint& Arrow, UBlueprint& Enemy, const UStaticMeshComponent& Source, bool bPoison)
	{
		Arrow.ParentClass = AActor::StaticClass();
		SetupArrowComponents(Arrow, Source, bPoison);
		const TCHAR* Category = bPoison ? TEXT("Poison Smoke") : TEXT("Fire Bomb");
		AddVariable(Arrow, TEXT("HasImpacted"), Boolean, TEXT("false"), TEXT("Impact"));
		AddVariable(Arrow, TEXT("StatusDamagePerTick"), NumericPin, bPoison ? TEXT("4.0") : TEXT("3.0"), Category, true);
		AddVariable(Arrow, TEXT("StatusTickCount"), Integer, bPoison ? TEXT("6") : TEXT("5"), Category, true);
		AddVariable(Arrow, TEXT("StatusTickInterval"), NumericPin, bPoison ? TEXT("0.75") : TEXT("0.8"), Category, true);
		if (bPoison)
		{
			AddVariable(Arrow, TEXT("AttackReduction"), NumericPin, TEXT("0.30"), Category, true);
		}
		else
		{
			AddVariable(Arrow, TEXT("BlastDamage"), NumericPin, TEXT("20.0"), Category, true);
			AddVariable(Arrow, TEXT("BlastRadius"), NumericPin, TEXT("300.0"), Category, true);
			AddVariable(Arrow, TEXT("ExplosionScale"), NumericPin, TEXT("2.0"), Category, true);
		}

		FBlueprintEditorUtils::RefreshAllNodes(&Arrow);
		if (!Compile(Arrow)) return false;
		FGraph G{*Arrow.UbergraphPages[0]};
		const int32 SetupY = EndOfGraph(G.Graph);
		auto* Begin = G.Add<UK2Node_Event>(0, SetupY, [](auto& Node)
		{
			Node.EventReference.SetExternalMember(TEXT("ReceiveBeginPlay"), AActor::StaticClass());
			Node.bOverrideFunction = true;
		});
		auto* Collision = G.Get(TEXT("ImpactCollision"), 0, SetupY + 120);
		auto* Owner = G.Call(AActor::StaticClass(), TEXT("GetOwner"), 0, SetupY + 185);
		auto* IgnoreOwner = G.Call(UPrimitiveComponent::StaticClass(), TEXT("IgnoreActorWhenMoving"), 270, SetupY);
		G.Exec(Begin, IgnoreOwner);
		G.Link(Collision, TEXT("ImpactCollision"), IgnoreOwner, TEXT("self"));
		G.Link(Owner, TEXT("ReturnValue"), IgnoreOwner, TEXT("Actor"));
		G.Value(IgnoreOwner, TEXT("bShouldIgnore"), TEXT("true"));
		auto* Attachments = G.Call(AActor::StaticClass(), TEXT("GetAttachedActors"), 545, SetupY);
		
		G.Link(Owner, TEXT("ReturnValue"), Attachments, TEXT("self"));
		auto* MacroAssetSetup = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
		auto* EachSetup = FindObjectChecked<UEdGraph>(MacroAssetSetup, TEXT("ForEachLoop"));
		auto* LoopSetup = G.Add<UK2Node_MacroInstance>(815, SetupY, [EachSetup](auto& Node) { Node.SetMacroGraph(EachSetup); });
		G.Link(IgnoreOwner, TEXT("then"), LoopSetup, TEXT("Exec"));
		G.Link(Attachments, TEXT("OutActors"), LoopSetup, TEXT("Array"));
		auto* IgnoreAttached = G.Call(UPrimitiveComponent::StaticClass(), TEXT("IgnoreActorWhenMoving"), 1070, SetupY);
		G.Exec(LoopSetup, IgnoreAttached, TEXT("LoopBody"));
		G.Link(Collision, TEXT("ImpactCollision"), IgnoreAttached, TEXT("self"));
		G.Link(LoopSetup, TEXT("Array Element"), IgnoreAttached, TEXT("Actor"));
		G.Value(IgnoreAttached, TEXT("bShouldIgnore"), TEXT("true"));
		G.Comment(TEXT("Ignore the archer and the regular arrow already on the bow"), -50, SetupY - 80, 1460, 390);
		const int32 Top = SetupY + 480;
		auto* Resolve = G.Event(TEXT("ResolveImpact"), 0, Top + 610);
		Resolve->CreateUserDefinedPin(TEXT("HitActor"), Type(Schema::PC_Object, AActor::StaticClass()), EGPD_Output);
		if (!Compile(Arrow)) return false;

		auto* Stop = Bind(G, Arrow, TEXT("ArrowFlight"), UProjectileMovementComponent::StaticClass(), TEXT("OnProjectileStop"), 0, Top);
		auto* BreakHit = G.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"), 255, Top + 110);
		G.Link(Stop, TEXT("ImpactResult"), BreakHit, TEXT("Hit"));
		auto* ResolveStop = G.Call(Arrow.GeneratedClass, TEXT("ResolveImpact"), 575, Top);
		G.Exec(Stop, ResolveStop);
		G.Link(BreakHit, TEXT("HitActor"), ResolveStop, TEXT("HitActor"));

		auto* Overlap = Bind(G, Arrow, TEXT("ImpactCollision"), USphereComponent::StaticClass(), TEXT("OnComponentBeginOverlap"), 0, Top + 290);
		auto* OverlapEnemy = CastEnemy(G, Enemy, 280, Top + 290);
		G.Exec(Overlap, OverlapEnemy);
		G.Link(Overlap, TEXT("OtherActor"), OverlapEnemy, TEXT("Object"));
		auto* ResolveEnemy = G.Call(Arrow.GeneratedClass, TEXT("ResolveImpact"), 575, Top + 290);
		G.Exec(OverlapEnemy, ResolveEnemy);
		G.Link(OverlapEnemy->GetCastResultPin(), ResolveEnemy->FindPin(TEXT("HitActor")));
		G.Comment(TEXT("Detect a live target overlap or a blocking surface hit"), -50, Top - 75, 920, 580);

		const int32 Y = Top + 610;
		auto* HitFlag = G.Get(TEXT("HasImpacted"), 75, Y + 120);
		auto* Gate = G.Add<UK2Node_IfThenElse>(245, Y);
		G.Exec(Resolve, Gate);
		G.Link(HitFlag, TEXT("HasImpacted"), Gate, TEXT("Condition"));
		auto* Mark = G.Set(TEXT("HasImpacted"), 460, Y);
		G.Value(Mark, TEXT("HasImpacted"), TEXT("true"));
		G.Exec(Gate, Mark, TEXT("else"));

		if (bPoison)
		{
			auto* Direct = CastEnemy(G, Enemy, 700, Y);
			G.Exec(Mark, Direct);
			G.Link(Resolve, TEXT("HitActor"), Direct, TEXT("Object"));
			WireArrowStatus(G, Enemy, true, Direct->GetCastResultPin(), Direct, 1090, Y);
			G.Comment(TEXT("Attach poison to the enemy struck by the arrow"), -50, Y - 80, 1750, 510);
		}
		else
		{
			auto* Boom = G.Call(UGameplayStatics::StaticClass(), TEXT("SpawnEmitterAtLocation"), 725, Y);
			auto* Location = G.Call(AActor::StaticClass(), TEXT("K2_GetActorLocation"), 450, Y + 150);
			auto* ScaleNum = G.Get(TEXT("ExplosionScale"), 420, Y + 220);
			auto* ScaleVector = G.Math(TEXT("MakeVector"), 625, Y + 220);
			for (FName Axis : {FName(TEXT("X")), FName(TEXT("Y")), FName(TEXT("Z"))})
			{
				G.Link(ScaleNum, TEXT("ExplosionScale"), ScaleVector, Axis);
			}
			G.Link(ScaleVector, TEXT("ReturnValue"), Boom, TEXT("Scale"));
			G.Link(Location, TEXT("ReturnValue"), Boom, TEXT("Location"));
			G.Object(Boom, TEXT("EmitterTemplate"), LoadEffect(TEXT("/Game/StarterContent/Particles/P_Explosion.P_Explosion")));
			G.Exec(Mark, Boom);

			auto* Find = G.Call(UGameplayStatics::StaticClass(), TEXT("GetAllActorsOfClass"), 1040, Y);
			G.Object(Find, TEXT("ActorClass"), Enemy.GeneratedClass);
			G.Exec(Boom, Find);
			auto* MacroAsset = LoadObject<UBlueprint>(nullptr, TEXT("/Engine/EditorBlueprintResources/StandardMacros.StandardMacros"));
			auto* Each = FindObjectChecked<UEdGraph>(MacroAsset, TEXT("ForEachLoop"));
			auto* Loop = G.Add<UK2Node_MacroInstance>(1340, Y, [Each](auto& Node) { Node.SetMacroGraph(Each); });
			G.Link(Find, TEXT("then"), Loop, TEXT("Exec"));
			G.Link(Find, TEXT("OutActors"), Loop, TEXT("Array"));
			auto* Distance = G.Call(AActor::StaticClass(), TEXT("GetDistanceTo"), 1390, Y + 245);
			G.Link(Loop, TEXT("Array Element"), Distance, TEXT("OtherActor"));
			auto* Radius = G.Get(TEXT("BlastRadius"), 1385, Y + 330);
			auto* InRange = G.Math(TEXT("LessEqual_DoubleDouble"), 1620, Y + 220);
			G.Link(Distance, TEXT("ReturnValue"), InRange, TEXT("A"));
			G.Link(Radius, TEXT("BlastRadius"), InRange, TEXT("B"));
			auto* IsLiving = G.Call(AActor::StaticClass(), TEXT("GetActorEnableCollision"), 1450, Y + 400);
			G.Link(Loop, TEXT("Array Element"), IsLiving, TEXT("self"));
			auto* CanDamage = G.Math(TEXT("BooleanAND"), 1820, Y + 220);
			G.Link(InRange, TEXT("ReturnValue"), CanDamage, TEXT("A"));
			G.Link(IsLiving, TEXT("ReturnValue"), CanDamage, TEXT("B"));
			auto* Decide = G.Add<UK2Node_IfThenElse>(1720, Y);
			G.Exec(Loop, Decide, TEXT("LoopBody"));
			G.Link(CanDamage, TEXT("ReturnValue"), Decide, TEXT("Condition"));

			auto* ToEnemy = CastEnemy(G, Enemy, 1930, Y);
			G.Exec(Decide, ToEnemy);
			G.Link(Loop, TEXT("Array Element"), ToEnemy, TEXT("Object"));
			auto* Damage = G.Call(Enemy.GeneratedClass, TEXT("EditHealth"), 2175, Y);
			G.Exec(ToEnemy, Damage);
			G.Link(ToEnemy->GetCastResultPin(), Damage->FindPin(TEXT("self")));
			auto* Blast = G.Get(TEXT("BlastDamage"), 1940, Y + 380);
			auto* Negate = G.Math(TEXT("Subtract_DoubleDouble"), 2125, Y + 380);
			G.Value(Negate, TEXT("A"), TEXT("0.0"));
			G.Link(Blast, TEXT("BlastDamage"), Negate, TEXT("B"));
			G.Link(Negate, TEXT("ReturnValue"), Damage, TEXT("Amount"));
			auto* AliveAfterBlast = G.Add<UK2Node_IfThenElse>(2400, Y);
			G.Exec(Damage, AliveAfterBlast);
			G.Link(IsLiving, TEXT("ReturnValue"), AliveAfterBlast, TEXT("Condition"));
			WireArrowStatus(G, Enemy, false, ToEnemy->GetCastResultPin(), AliveAfterBlast, 2770, Y);

			auto* Destroy = G.Call(AActor::StaticClass(), TEXT("K2_DestroyActor"), 1600, Y + 490);
			G.Exec(Loop, Destroy, TEXT("Completed"));
			G.Comment(TEXT("Explode on impact, damage enemies in range and burn survivors"), -50, Y - 80, 3200, 760);
		}

		return !G.bFailed && Compile(Arrow);
	}
	bool AddAimFunction(UBlueprint& Player)
	{
		auto* Graph = FBlueprintEditorUtils::CreateNewGraph(&Player, TEXT("GetElementalAimTransform"),
			UEdGraph::StaticClass(), Schema::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UClass>(&Player, Graph, true, nullptr);
		FGraph G{*Graph};
		auto* Entry = CastChecked<UK2Node_FunctionEntry>(Graph->Nodes[0]);
		auto* Result = G.Add<UK2Node_FunctionResult>(1960, 0,
			[Entry](auto& Node) { Node.FunctionReference = Entry->FunctionReference; });
		Result->CreateUserDefinedPin(TEXT("ShotTransform"), Type(Schema::PC_Struct, TBaseStructure<FTransform>::Get()), EGPD_Input);

		auto* Camera = G.Call(UGameplayStatics::StaticClass(), TEXT("GetPlayerCameraManager"), 0, 180);
		auto* CameraLocation = G.Call(APlayerCameraManager::StaticClass(), TEXT("GetCameraLocation"), 260, 160);
		auto* CameraRotation = G.Call(APlayerCameraManager::StaticClass(), TEXT("GetCameraRotation"), 260, 300);
		G.Link(Camera, TEXT("ReturnValue"), CameraLocation, TEXT("self"));
		G.Link(Camera, TEXT("ReturnValue"), CameraRotation, TEXT("self"));
		auto* Forward = G.Math(TEXT("GetForwardVector"), 495, 310);
		G.Link(CameraRotation, TEXT("ReturnValue"), Forward, TEXT("InRot"));
		auto* Range = G.Math(TEXT("Multiply_VectorFloat"), 680, 310);
		G.Value(Range, TEXT("B"), TEXT("10000.0"));
		G.Link(Forward, TEXT("ReturnValue"), Range, TEXT("A"));
		auto* TraceEnd = G.Math(TEXT("Add_VectorVector"), 845, 220);
		G.Link(CameraLocation, TEXT("ReturnValue"), TraceEnd, TEXT("A"));
		G.Link(Range, TEXT("ReturnValue"), TraceEnd, TEXT("B"));

		auto* Trace = G.Call(UKismetSystemLibrary::StaticClass(), TEXT("LineTraceSingle"), 650, 0);
		G.Exec(Entry, Trace);
		G.Link(CameraLocation, TEXT("ReturnValue"), Trace, TEXT("Start"));
		G.Link(TraceEnd, TEXT("ReturnValue"), Trace, TEXT("End"));
		G.Value(Trace, TEXT("TraceChannel"), TEXT("TraceTypeQuery1"));
		G.Value(Trace, TEXT("bIgnoreSelf"), TEXT("true"));
		auto* Break = G.Call(UGameplayStatics::StaticClass(), TEXT("BreakHitResult"), 925, 120);
		G.Link(Trace, TEXT("OutHit"), Break, TEXT("Hit"));
		auto* Aim = G.Math(TEXT("SelectVector"), 1200, 110);
		G.Link(Break, TEXT("ImpactPoint"), Aim, TEXT("A"));
		G.Link(TraceEnd, TEXT("ReturnValue"), Aim, TEXT("B"));
		G.Link(Trace, TEXT("ReturnValue"), Aim, TEXT("bPickA"));

		auto* Mesh = G.Get(TEXT("Mesh"), 690, 480);
		auto* Socket = G.Call(USceneComponent::StaticClass(), TEXT("GetSocketLocation"), 920, 480);
		G.Value(Socket, TEXT("InSocketName"), TEXT("arrow_socket"));
		G.Link(Mesh, TEXT("Mesh"), Socket, TEXT("self"));
		auto* Arc = G.Call(UGameplayStatics::StaticClass(), TEXT("BlueprintSuggestProjectileVelocity"), 1080, 0);
		G.Exec(Trace, Arc);
		G.Value(Arc, TEXT("LaunchSpeed"), TEXT("3000.0"));
		G.Value(Arc, TEXT("OverrideGravityZ"), TEXT("-637.0"));
		G.Value(Arc, TEXT("TraceOption"), TEXT("DoNotTrace"));
		G.Link(Socket, TEXT("ReturnValue"), Arc, TEXT("StartLocation"));
		G.Link(Aim, TEXT("ReturnValue"), Arc, TEXT("EndLocation"));
		auto* ArcRotation = G.Math(TEXT("Conv_VectorToRotator"), 1380, 155);
		G.Link(Arc, TEXT("TossVelocity"), ArcRotation, TEXT("InVec"));
		auto* DirectRotation = G.Math(TEXT("FindLookAtRotation"), 1360, 370);
		G.Link(Socket, TEXT("ReturnValue"), DirectRotation, TEXT("Start"));
		G.Link(Aim, TEXT("ReturnValue"), DirectRotation, TEXT("Target"));
		auto* Rotation = G.Math(TEXT("SelectRotator"), 1590, 175);
		G.Link(ArcRotation, TEXT("ReturnValue"), Rotation, TEXT("A"));
		G.Link(DirectRotation, TEXT("ReturnValue"), Rotation, TEXT("B"));
		G.Link(Arc, TEXT("ReturnValue"), Rotation, TEXT("bPickA"));
		auto* Transform = G.Math(TEXT("MakeTransform"), 1780, 175);
		G.Link(Socket, TEXT("ReturnValue"), Transform, TEXT("Location"));
		G.Link(Rotation, TEXT("ReturnValue"), Transform, TEXT("Rotation"));
		G.Exec(Arc, Result);
		G.Link(Transform, TEXT("ReturnValue"), Result, TEXT("ShotTransform"));
		return !G.bFailed && Compile(Player);
	}

	void WireAbility(FGraph& G, UBlueprint& Player, UBlueprint& Arrow, const TCHAR* InputName,
		FName Cooldown, FName ReadyAt, const TCHAR* Title, int32 X, int32 Y)
	{
		auto* Input = G.Find(InputName);
		Input->NodePosX = X;
		Input->NodePosY = Y;


		auto* Aim = G.Get(TEXT("isAiming?"), X + 25, Y + 120);
		auto* Aiming = G.Add<UK2Node_IfThenElse>(X + 200, Y);
		G.Exec(Input, Aiming, TEXT("Pressed"));
		G.Link(Aim, TEXT("isAiming?"), Aiming, TEXT("Condition"));
		auto* Time = G.Call(UGameplayStatics::StaticClass(), TEXT("GetTimeSeconds"), X + 225, Y + 180);
		auto* ReadyTime = G.Get(ReadyAt, X + 225, Y + 240);
		auto* OffCooldown = G.Math(TEXT("GreaterEqual_DoubleDouble"), X + 445, Y + 180);
		G.Link(Time, TEXT("ReturnValue"), OffCooldown, TEXT("A"));
		G.Link(ReadyTime, ReadyAt, OffCooldown, TEXT("B"));
		auto* Ready = G.Add<UK2Node_IfThenElse>(X + 470, Y);
		G.Exec(Aiming, Ready);
		G.Link(OffCooldown, TEXT("ReturnValue"), Ready, TEXT("Condition"));

		auto* ShotTransform = G.Call(Player.GeneratedClass, TEXT("GetElementalAimTransform"), X + 720, Y);
		auto* Spawn = NewObject<UK2Node_SpawnActorFromClass>(&G.Graph, NAME_None, RF_Transactional);
		G.Graph.AddNode(Spawn, false, false);
		Spawn->CreateNewGuid();
		Spawn->NodePosX = X + 1000;
		Spawn->NodePosY = Y;
		Spawn->AllocateDefaultPins();
		Spawn->PostPlacedNewNode();
		G.Object(Spawn, TEXT("Class"), Arrow.GeneratedClass);
		G.Value(Spawn, TEXT("CollisionHandlingOverride"), TEXT("AlwaysSpawn"));
		auto* Self = G.Add<UK2Node_Self>(X + 720, Y + 125);
		G.Link(Self, TEXT("self"), Spawn, TEXT("Owner"));
		G.Link(Self, TEXT("self"), Spawn, TEXT("Instigator"));
		G.Exec(Ready, ShotTransform);
		G.Exec(ShotTransform, Spawn);
		G.Link(ShotTransform, TEXT("ShotTransform"), Spawn, TEXT("SpawnTransform"));
		auto* Seconds = G.Get(Cooldown, X + 1000, Y + 275);
		auto* EndTime = G.Math(TEXT("Add_DoubleDouble"), X + 1230, Y + 230);
		G.Link(Time, TEXT("ReturnValue"), EndTime, TEXT("A"));
		G.Link(Seconds, Cooldown, EndTime, TEXT("B"));
		auto* Lock = G.Set(ReadyAt, X + 1300, Y);
		G.Exec(Spawn, Lock);
		G.Link(EndTime, TEXT("ReturnValue"), Lock, ReadyAt);
		G.Comment(Title, X - 50, Y - 90, 1630, 500);
	}

	bool EditPlayer(UBlueprint& Player, UBlueprint& Enemy, UBlueprint& Fire, UBlueprint& Smoke)
	{
		AddVariable(Player, TEXT("FireBombCooldownSeconds"), NumericPin, TEXT("8.0"), TEXT("Abilities|Fire Bomb"), true);
		AddVariable(Player, TEXT("PoisonCooldownSeconds"), NumericPin, TEXT("12.0"), TEXT("Abilities|Poison Smoke"), true);
		AddVariable(Player, TEXT("FireReadyAt"), NumericPin, TEXT("0.0"), TEXT("Abilities|Fire Bomb"));
		AddVariable(Player, TEXT("PoisonReadyAt"), NumericPin, TEXT("0.0"), TEXT("Abilities|Poison Smoke"));
		FGraph G{*Player.UbergraphPages[0]};
        FBlueprintEditorUtils::RemoveNode(&Player, G.Find(TEXT("K2Node_CallFunction_21")));
        FBlueprintEditorUtils::RemoveNode(&Player, G.Find(TEXT("K2Node_CallFunction_22")));
        if (!AddAimFunction(Player)) return false;

		
		const int32 Y = EndOfGraph(G.Graph);
		WireAbility(G, Player, Fire, TEXT("K2Node_InputKey_2"),
			TEXT("FireBombCooldownSeconds"), TEXT("FireReadyAt"), TEXT("Q - Fire Bomb while aiming"), 0, Y);
		WireAbility(G, Player, Smoke, TEXT("K2Node_InputKey_3"),
			TEXT("PoisonCooldownSeconds"), TEXT("PoisonReadyAt"), TEXT("R - Poison Arrow while aiming"), 0, Y + 600);

		auto* Old = G.Find(TEXT("K2Node_CallFunction_23"));
		auto* Out = Old->FindPinChecked(TEXT("ReturnValue"))->LinkedTo[0];
		auto* Attacker = Old->FindPinChecked(TEXT("self"))->LinkedTo[0];
		auto* BaseDamage = Old->FindPinChecked(TEXT("BaseDamage"))->LinkedTo[0];
		auto* Multiplier = G.Get(AttackScale, Old->NodePosX - 240, Old->NodePosY + 120, Enemy.GeneratedClass);
		auto* Adjust = G.Math(TEXT("Multiply_DoubleDouble"), Old->NodePosX, Old->NodePosY);
		FBlueprintEditorUtils::RemoveNode(&Player, Old);
		G.Link(Attacker, Multiplier->FindPin(TEXT("self")));
		G.Link(Multiplier->FindPin(AttackScale), Adjust->FindPin(TEXT("B")));
		G.Link(BaseDamage, Adjust->FindPin(TEXT("A")));
		G.Link(Adjust->FindPin(TEXT("ReturnValue")), Out);

		return !G.bFailed && Compile(Player);
	}

	void InstallBlueprintAbilities()
	{
		auto* Player = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Characters/BP_CharacterBase.BP_CharacterBase"));
		auto* Enemy = LoadObject<UBlueprint>(nullptr, TEXT("/Game/AI/BP_AI.BP_AI"));
		auto* Regular = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Blueprints/BP_Arrow.BP_Arrow"));
		auto* Fire = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Blueprints/BP_FireBombArrow.BP_FireBombArrow"));
		auto* Smoke = LoadObject<UBlueprint>(nullptr, TEXT("/Game/Blueprints/BP_PoisonSmokeArrow.BP_PoisonSmokeArrow"));
		check(Player && Enemy && Regular && Fire && Smoke);
		if (Player->FunctionGraphs.ContainsByPredicate([](const UEdGraph* G) { return G->GetFName() == TEXT("GetElementalAimTransform"); }))
		{
			return;
		}

		const UStaticMeshComponent* Source = nullptr;
		for (USCS_Node* Node : Regular->SimpleConstructionScript->GetAllNodes())
		{
			if (auto* Mesh = Cast<UStaticMeshComponent>(Node->ComponentTemplate); Mesh && Mesh->GetStaticMesh())
			{
				Source = Mesh;
				break;
			}
		}
		check(Source);
		const bool bSucceeded = EditEnemy(*Enemy) && EditArrow(*Fire, *Enemy, *Source, false)
			&& EditArrow(*Smoke, *Enemy, *Source, true) && EditPlayer(*Player, *Enemy, *Fire, *Smoke)
			&& Save(*Fire) && Save(*Smoke) && Save(*Enemy) && Save(*Player);
		if (!bSucceeded) { for (UBlueprint* BP : {Player, Enemy, Fire, Smoke}) BP->GetOutermost()->SetDirtyFlag(false); }
        UE_LOG(LogTemp, Display, TEXT("BlueprintElemental saved=%d"), bSucceeded);
	}

	struct FBlueprintElementalSetup
	{
		FBlueprintElementalSetup()
		{
			FEditorDelegates::OnEditorInitialized.AddLambda([](double) { InstallBlueprintAbilities(); });
		}
	};

	FBlueprintElementalSetup Setup;
}

#endif // WITH_EDITOR
