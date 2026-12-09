/**
 * @file ComponentSerialization.h
 * @brief Any described component's fields to and from JSON, so scene files need no code per component.
 */
#ifndef HEPHAESTIAN_COMPONENTSERIALIZATION_H
#define HEPHAESTIAN_COMPONENTSERIALIZATION_H

#include <string_view>

#include "glaze/glaze.hpp"

#include "Hephaestian/ECS/ComponentDescription.h"

namespace Hephaestian
{

/**
 * @brief Reads a component's Saved fields from its block. Fields the block doesn't mention keep their defaults; a
 * value of the wrong kind, or a field the component doesn't have, is skipped with a warning.
 * @param Description The component's description.
 * @param ComponentBlock The JSON object under the component's name, like { "movementSpeed": 3 }.
 * @param ComponentData The component to fill (from m_AddComponent).
 * @param EntityLabelForWarnings Where it comes from, for the warnings ("Scene Main.scene.json: entity 'Player'").
 */
void readComponentFieldsFromJson(const ComponentDescription& Description, const glz::generic& ComponentBlock, void* ComponentData, std::string_view EntityLabelForWarnings);

/**
 * @brief A component's Saved fields as a JSON object, numbers rounded to 4 decimals (like the rest of the scene file).
 * @param Description The component's description.
 * @param ComponentData The component (from m_TryGetConstComponent).
 * @return Like { "movementSpeed": 3, "sprintMultiplier": 5 }.
 */
[[nodiscard]] glz::generic writeComponentFieldsToJson(const ComponentDescription& Description, const void* ComponentData);

}

#endif // !HEPHAESTIAN_COMPONENTSERIALIZATION_H