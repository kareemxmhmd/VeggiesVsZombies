#include "Placement.h"

PlacementSystem::PlacementSystem(Rectangle playableBounds)
    : playableBounds_(playableBounds) {}

bool PlacementSystem::IsInsideBounds(Vector2 position, float radius) const {
    const float minX = playableBounds_.x + radius;
    const float maxX = playableBounds_.x + playableBounds_.width - radius;
    const float minY = playableBounds_.y + radius;
    const float maxY = playableBounds_.y + playableBounds_.height - radius;

    return position.x >= minX && position.x <= maxX && position.y >= minY && position.y <= maxY;
}

bool PlacementSystem::IsOverlapping(Vector2 position, float radius, const std::vector<Plant>& existingPlants) const {
    for (const Plant& plant : existingPlants) {
        if (CheckCollisionCircles(position, radius, plant.position, plant.radius)) {
            return true;
        }
    }
    return false;
}

PlacementStatus PlacementSystem::Validate(Vector2 position, float radius,
                                          const std::vector<Plant>& existingPlants) const {
    if (!IsInsideBounds(position, radius)) {
        return PlacementStatus::OutOfBounds;
    }
    if (IsOverlapping(position, radius, existingPlants)) {
        return PlacementStatus::Overlapping;
    }
    return PlacementStatus::Valid;
}

bool PlacementSystem::CanPlace(Vector2 position, float radius, const std::vector<Plant>& existingPlants) const {
    return Validate(position, radius, existingPlants) == PlacementStatus::Valid;
}

Rectangle PlacementSystem::GetBounds() const {
    return playableBounds_;
}
