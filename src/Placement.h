#pragma once

#include "Plant.h"
#include "raylib.h"
#include <vector>

enum class PlacementStatus {
    Valid = 0,
    OutOfBounds,
    Overlapping
};

class PlacementSystem {
public:
    explicit PlacementSystem(Rectangle playableBounds);

    bool IsInsideBounds(Vector2 position, float radius) const;
    bool IsOverlapping(Vector2 position, float radius, const std::vector<Plant>& existingPlants) const;
    PlacementStatus Validate(Vector2 position, float radius, const std::vector<Plant>& existingPlants) const;
    bool CanPlace(Vector2 position, float radius, const std::vector<Plant>& existingPlants) const;
    Rectangle GetBounds() const;

private:
    Rectangle playableBounds_;
};
