/**
 * @file ComponentSerialization.cpp
 * @brief One case per field type (never per component), both ways.
 */
#include "Hephaestian/ECS/ComponentSerialization.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

#include <glm/glm.hpp>

#include <Vulkanised/Logger.h>

namespace Hephaestian
{

namespace
{
	/**
	 * @brief Rounds a number for a scene file, in double precision so it's written short: 0.0025, not 0.0024999999441206455.
	 * @param ValueToRound The number (a float field widened to double).
	 * @return It rounded to 4 decimals, and never "-0".
	 */
	[[nodiscard]] double roundNumberForSceneFile(double ValueToRound) noexcept
	{
		const double RoundedValue = std::round(ValueToRound * 10000.0) / 10000.0;
		return RoundedValue == 0.0 ? 0.0 : RoundedValue;
	}

	/**
	 * @brief Reads a JSON array of exactly NumberCount numbers (a vec2, vec3 or colour).
	 * @param JsonValue The value from the file.
	 * @param OutNumbers Where the numbers go (&Vector.x: glm vectors are contiguous floats). Untouched on failure.
	 * @return False if it isn't an array of exactly NumberCount numbers.
	 */
	template <std::size_t NumberCount>
	[[nodiscard]] bool readNumberArray(const glz::generic& JsonValue, float* OutNumbers)
	{
		if (!JsonValue.is_array() || JsonValue.get_array().size() != NumberCount)
		{
			return false;
		}
		const glz::generic::array_t& Elements = JsonValue.get_array();
		if (!std::ranges::all_of(Elements, [](const glz::generic& Element) { return Element.is_number(); }))
		{
			return false;
		}
		for (std::size_t ElementIndex = 0; ElementIndex < NumberCount; ++ElementIndex)
		{
			OutNumbers[ElementIndex] = static_cast<float>(Elements[ElementIndex].get_number());
		}
		return true;
	}

	/**
	 * @brief Floats as a JSON array, rounded.
	 * @param Numbers The first float (&Vector.x).
	 * @param NumberCount How many.
	 * @return Like [0, 1.7, 3].
	 */
	[[nodiscard]] glz::generic makeNumberArray(const float* Numbers, std::size_t NumberCount)
	{
		glz::generic::array_t Elements;
		for (std::size_t ElementIndex = 0; ElementIndex < NumberCount; ++ElementIndex)
		{
			glz::generic Element;
			Element = roundNumberForSceneFile(Numbers[ElementIndex]);
			Elements.push_back(std::move(Element));
		}
		glz::generic ArrayValue;
		ArrayValue = Elements;
		return ArrayValue;
	}
}

void readComponentFieldsFromJson(const ComponentDescription& Description, const glz::generic& ComponentBlock, void* ComponentData, std::string_view EntityLabelForWarnings)
{
	if (!ComponentBlock.is_object())
	{
		LOGW("{}: \"{}\" should be an object ({{ ... }}), keeping its defaults.", EntityLabelForWarnings, Description.m_ComponentName);
		return;
	}
	const glz::generic::object_t& FieldValuesByName = ComponentBlock.get_object();

	// 1. EVERY SAVED FIELD the block mentions
	for (const ComponentFieldDescription& Field : Description.m_Fields)
	{
		if (!hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Saved))
		{
			continue;
		}
		const auto FoundValue = FieldValuesByName.find(Field.m_FieldName);
		if (FoundValue == FieldValuesByName.end())
		{
			continue;	// Not in the file: keeps its default
		}
		const glz::generic& FieldValue = FoundValue->second;

		bool IsValueReadable{ false };
		switch (Field.m_FieldType)
		{
		case ComponentFieldType::Boolean:
			if (FieldValue.is_boolean())
			{
				accessComponentField<bool>(ComponentData, Field) = FieldValue.get_boolean();
				IsValueReadable = true;
			}
			break;
		case ComponentFieldType::UnsignedInteger:
			// Out of range would be undefined behaviour when converted, so it counts as unreadable
			if (FieldValue.is_number() && FieldValue.get_number() >= 0.0 && FieldValue.get_number() <= static_cast<double>(std::numeric_limits<std::uint32_t>::max()))
			{
				accessComponentField<std::uint32_t>(ComponentData, Field) = static_cast<std::uint32_t>(FieldValue.get_number());
				IsValueReadable = true;
			}
			break;
		case ComponentFieldType::Float:
			if (FieldValue.is_number())
			{
				accessComponentField<float>(ComponentData, Field) = static_cast<float>(FieldValue.get_number());
				IsValueReadable = true;
			}
			break;
		case ComponentFieldType::Vector2:
			IsValueReadable = readNumberArray<2>(FieldValue, &accessComponentField<glm::vec2>(ComponentData, Field).x);
			break;
		case ComponentFieldType::Vector3:
		case ComponentFieldType::Colour:
			IsValueReadable = readNumberArray<3>(FieldValue, &accessComponentField<glm::vec3>(ComponentData, Field).x);
			break;
		case ComponentFieldType::Text:
			if (FieldValue.is_string())
			{
				accessComponentField<std::string>(ComponentData, Field) = FieldValue.get_string();
				IsValueReadable = true;
			}
			break;
		}

		if (!IsValueReadable)
		{
			LOGW("{}: \"{}\".\"{}\" has the wrong kind of value, keeping its default.", EntityLabelForWarnings, Description.m_ComponentName, Field.m_FieldName);
		}
	}

	// 2. ANY KEY THAT ISN'T A SAVED FIELD: almost always a typo ("movementSped"), which would otherwise go unnoticed
	for (const auto& [FieldName, UnusedFieldValue] : FieldValuesByName)
	{
		const bool IsSavedField = std::ranges::any_of(Description.m_Fields, [&FieldName](const ComponentFieldDescription& Field)
			{
				return Field.m_FieldName == FieldName && hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Saved);
			});
		if (!IsSavedField)
		{
			LOGW("{}: \"{}\" has no saved field \"{}\", ignored.", EntityLabelForWarnings, Description.m_ComponentName, FieldName);
		}
	}
}

glz::generic writeComponentFieldsToJson(const ComponentDescription& Description, const void* ComponentData)
{
	glz::generic ComponentBlock;
	ComponentBlock.data = glz::generic::object_t{};	// An object even with no saved fields: "camera": {} rather than "camera": null

	for (const ComponentFieldDescription& Field : Description.m_Fields)
	{
		if (!hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Saved))
		{
			continue;
		}

		glz::generic& FieldValue = ComponentBlock[Field.m_FieldName];	// Added in description order, which glaze keeps when writing
		switch (Field.m_FieldType)
		{
		case ComponentFieldType::Boolean:
			FieldValue = accessComponentField<bool>(ComponentData, Field);
			break;
		case ComponentFieldType::UnsignedInteger:
			FieldValue = static_cast<double>(accessComponentField<std::uint32_t>(ComponentData, Field));
			break;
		case ComponentFieldType::Float:
			FieldValue = roundNumberForSceneFile(accessComponentField<float>(ComponentData, Field));
			break;
		case ComponentFieldType::Vector2:
			FieldValue = makeNumberArray(&accessComponentField<glm::vec2>(ComponentData, Field).x, 2);
			break;
		case ComponentFieldType::Vector3:
		case ComponentFieldType::Colour:
			FieldValue = makeNumberArray(&accessComponentField<glm::vec3>(ComponentData, Field).x, 3);
			break;
		case ComponentFieldType::Text:
			FieldValue = accessComponentField<std::string>(ComponentData, Field);
			break;
		}
	}
	return ComponentBlock;
}

}