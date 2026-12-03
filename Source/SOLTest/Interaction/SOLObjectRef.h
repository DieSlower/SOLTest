/*
* SOLTest
* Copyright © 2026 Acid Rain Studios LLC
*/

#pragma once

#include "CoreMinimal.h"

// What an overlay icon or a map body stands for: a registry body, a named asteroid (index into the icon layer's
// named-asteroid list), a dropped target (combat slot) or an NPC ship (population index)
enum class ESOLObjectKind : uint8
{
    None,
    Body,
    Asteroid,
    DroppedTarget,
    Ship,
};

// A reference to one selectable object (SDD 22 section 2.4); default = no object
struct FSOLObjectRef
{
    ESOLObjectKind Kind = ESOLObjectKind::None;
    int32 Index = INDEX_NONE;

    // Returns true for a kind other than None with a non-negative index
    bool IsValid() const { return Kind != ESOLObjectKind::None && Index >= 0; }

    // Two references are equal when kind and index match
    bool operator==(const FSOLObjectRef& other) const { return Kind == other.Kind && Index == other.Index; }
    bool operator!=(const FSOLObjectRef& other) const { return !(*this == other); }
};
