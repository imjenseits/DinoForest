#include "ForestInput.h"

#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"

UForestInput::UForestInput()
{
	Keys = CreateDefaultSubobject<UInputMappingContext>(TEXT("Keys"));
	const auto Action = [this](const TCHAR* Name, EInputActionValueType Type)
	{
		UInputAction* Made = CreateDefaultSubobject<UInputAction>(Name);
		Made->ValueType = Type;
		return Made;
	};
	Move = Action(TEXT("Move"), EInputActionValueType::Axis2D);
	Stick = Action(TEXT("Stick"), EInputActionValueType::Axis2D);
	Mouse = Action(TEXT("Mouse"), EInputActionValueType::Axis2D);
	Jump = Action(TEXT("Jump"), EInputActionValueType::Boolean);

	UInputModifierSwizzleAxis* Ahead = CreateDefaultSubobject<UInputModifierSwizzleAxis>(TEXT("Ahead"));      // a key gives x, forward is y
	UInputModifierNegate* Back = CreateDefaultSubobject<UInputModifierNegate>(TEXT("Back"));
	UInputModifierNegate* Upright = CreateDefaultSubobject<UInputModifierNegate>(TEXT("Upright"));             // the mouse counts down as up
	Upright->bX = Upright->bZ = false;
	UInputModifierDeadZone* Rest = CreateDefaultSubobject<UInputModifierDeadZone>(TEXT("Rest"));               // sticks never stand quite still

	const auto Map = [this](const UInputAction* To, const FKey& Key, std::initializer_list<UInputModifier*> Modifiers)
	{
		FEnhancedActionKeyMapping& Mapping = Keys->MapKey(To, Key);
		for (UInputModifier* Modifier : Modifiers)
		{
			Mapping.Modifiers.Add(Modifier);
		}
	};
	Map(Move, EKeys::W, { Ahead });
	Map(Move, EKeys::Up, { Ahead });
	Map(Move, EKeys::S, { Ahead, Back });
	Map(Move, EKeys::Down, { Ahead, Back });
	Map(Move, EKeys::A, { Back });
	Map(Move, EKeys::Left, { Back });
	Map(Move, EKeys::D, {});
	Map(Move, EKeys::Right, {});
	Map(Move, EKeys::Gamepad_Left2D, { Rest });
	Map(Stick, EKeys::Gamepad_Right2D, { Rest });
	Map(Mouse, EKeys::Mouse2D, { Upright });
	Map(Jump, EKeys::SpaceBar, {});
	Map(Jump, EKeys::Gamepad_FaceButton_Bottom, {});
}
