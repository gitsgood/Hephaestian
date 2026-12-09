/**
 * @file ComponentDescription.h
 * @brief Components described as data (name, fields, flags), so tools can handle any component without knowing its C++ type.
 */
#ifndef HEPHAESTIAN_COMPONENTDESCRIPTION_H
#define HEPHAESTIAN_COMPONENTDESCRIPTION_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <entt/entt.hpp>

#include <glm/glm.hpp>

#include "Hephaestian/Core/HashMap.h"

namespace Hephaestian
{

/**
 * @brief What a described field holds, so a tool knows how to read, show and write it.
 */
enum class ComponentFieldType : std::uint8_t
{
	Boolean,			///< bool
	UnsignedInteger,	///< std::uint32_t
	Float,				///< float
	Vector2,			///< glm::vec2
	Vector3,			///< glm::vec3
	Colour,				///< glm::vec3, picked as a colour
	Text				///< std::string
};

/**
 * @brief What a described field is for. Combine them with |.
 */
enum class ComponentFieldFlags : std::uint8_t
{
	None = 0,			///< Shown read-only, not saved, not sent
	Editable = 1 << 0,	///< The inspector shows a control for it
	Saved = 1 << 1,		///< Scene files hold it (only set it where that's actually true)
	Replicated = 1 << 2	///< Gameplay state the server sends to clients
};

/**
 * @brief Combines field flags.
 * @param LeftFlags Some flags.
 * @param RightFlags More flags.
 * @return Both sets.
 */
[[nodiscard]] constexpr ComponentFieldFlags operator|(ComponentFieldFlags LeftFlags, ComponentFieldFlags RightFlags) noexcept
{
	return static_cast<ComponentFieldFlags>(static_cast<std::uint8_t>(LeftFlags) | static_cast<std::uint8_t>(RightFlags));
}

/**
 * @brief Whether a set of field flags contains one flag.
 * @param Flags The set.
 * @param FlagToCheck The flag.
 * @return True if it's in the set.
 */
[[nodiscard]] constexpr bool hasComponentFieldFlag(ComponentFieldFlags Flags, ComponentFieldFlags FlagToCheck) noexcept
{
	return (static_cast<std::uint8_t>(Flags) & static_cast<std::uint8_t>(FlagToCheck)) != 0;
}

/**
 * @brief The field type matching a C++ member type (glm::vec3 is Vector3: use addColourField for colours).
 * @return The field type. Doesn't compile for a type with no field type.
 */
template <typename FieldValueType>
[[nodiscard]] consteval ComponentFieldType getComponentFieldTypeOf()
{
	if constexpr (std::is_same_v<FieldValueType, bool>) { return ComponentFieldType::Boolean; }
	else if constexpr (std::is_same_v<FieldValueType, std::uint32_t>) { return ComponentFieldType::UnsignedInteger; }
	else if constexpr (std::is_same_v<FieldValueType, float>) { return ComponentFieldType::Float; }
	else if constexpr (std::is_same_v<FieldValueType, glm::vec2>) { return ComponentFieldType::Vector2; }
	else if constexpr (std::is_same_v<FieldValueType, glm::vec3>) { return ComponentFieldType::Vector3; }
	else if constexpr (std::is_same_v<FieldValueType, std::string>) { return ComponentFieldType::Text; }
	else { static_assert(sizeof(FieldValueType) == 0, "This member type has no ComponentFieldType yet: add one."); }
}

/**
 * @brief One field of a described component.
 */
struct ComponentFieldDescription
{
	std::string m_FieldName;										///< As in scene files and scripts: "movementSpeed"
	std::string m_DisplayName;										///< As in the inspector: "Movement speed"
	ComponentFieldType m_FieldType{ ComponentFieldType::Float };	///< What it holds
	std::size_t m_ByteOffset{ 0 };									///< Where it starts inside the component
	ComponentFieldFlags m_Flags{ ComponentFieldFlags::None };		///< What it's for
	float m_EditStep{ 0.01f };										///< How much one pixel of dragging changes a number
};

/**
 * @brief A component described as data: its name and fields, and how to find it on an entity.
 */
struct ComponentDescription
{
	std::string m_ComponentName;					///< As in scene files and scripts: "freeFlyController"
	std::string m_DisplayName;						///< As in the inspector: "Free-fly controller"
	std::size_t m_ComponentSizeInBytes{ 0 };		///< sizeof the component
	std::vector<ComponentFieldDescription> m_Fields;	///< In the order they're shown

	/// The entity's component, or nullptr if it has none (no C++ type needed by the caller)
	void* (*m_TryGetComponent)(entt::registry& Registry, entt::entity Entity) { nullptr };
	/// The same, for reading only (saving a scene, later sending a snapshot)
	const void* (*m_TryGetConstComponent)(const entt::registry& Registry, entt::entity Entity) { nullptr };
	/// Gives the entity the component at its default values, or returns the one it already has
	void* (*m_AddComponent)(entt::registry& Registry, entt::entity Entity) { nullptr };
	/// Scene files read and write its Saved fields generically, in a block named m_ComponentName. False while its saving
	/// is still hand-written (SceneSerialization.cpp), as for components holding asset references.
	bool m_IsLoadedAndSavedByDescription{ false };
};

/**
 * @brief A described field inside a component, as its C++ type.
 * @param ComponentData The component (from ComponentDescription::m_TryGetComponent).
 * @param Field The field. Its m_FieldType must match FieldValueType.
 * @return The field itself (writing to it changes the component).
 */
template <typename FieldValueType>
[[nodiscard]] FieldValueType& accessComponentField(void* ComponentData, const ComponentFieldDescription& Field)
{
	return *reinterpret_cast<FieldValueType*>(static_cast<std::byte*>(ComponentData) + Field.m_ByteOffset);
}

/**
 * @brief A described field inside a component, read-only.
 * @param ComponentData The component (from ComponentDescription::m_TryGetConstComponent).
 * @param Field The field. Its m_FieldType must match FieldValueType.
 * @return The field.
 */
template <typename FieldValueType>
[[nodiscard]] const FieldValueType& accessComponentField(const void* ComponentData, const ComponentFieldDescription& Field)
{
	return *reinterpret_cast<const FieldValueType*>(static_cast<const std::byte*>(ComponentData) + Field.m_ByteOffset);
}

/**
 * @brief Adds fields to a component description, from member pointers (their type and offset are worked out).
 *
 * Returned by ComponentDescriptionRegistry::describeComponent, so the fields can be chained:
 * describeComponent<X>(...).addField(...).addField(...);
 */
template <typename ComponentType>
class ComponentDescriptionBuilder
{
public:
	/**
	 * @brief Fills a description that already belongs to the registry.
	 * @param DescriptionToFill The description.
	 */
	explicit ComponentDescriptionBuilder(ComponentDescription& DescriptionToFill) : m_Description(DescriptionToFill) {}

	/**
	 * @brief Describes one member of the component.
	 * @param FieldMember The member (&Components::X::m_Something).
	 * @param FieldName Its name in scene files and scripts.
	 * @param DisplayName Its name in the inspector.
	 * @param Flags What it's for.
	 * @param EditStep How much one pixel of dragging changes it (numbers only).
	 * @return This builder, for the next field.
	 */
	template <typename FieldValueType>
	ComponentDescriptionBuilder& addField(FieldValueType ComponentType::* FieldMember, std::string_view FieldName, std::string_view DisplayName,
		ComponentFieldFlags Flags, float EditStep = 0.01f)
	{
		return addFieldOfType(calculateFieldByteOffset(FieldMember), getComponentFieldTypeOf<FieldValueType>(), FieldName, DisplayName, Flags, EditStep);
	}

	/**
	 * @brief Describes a glm::vec3 member holding a colour (shown with a colour picker).
	 * @param FieldMember The member.
	 * @param FieldName Its name in scene files and scripts.
	 * @param DisplayName Its name in the inspector.
	 * @param Flags What it's for.
	 * @return This builder, for the next field.
	 */
	ComponentDescriptionBuilder& addColourField(glm::vec3 ComponentType::* FieldMember, std::string_view FieldName, std::string_view DisplayName, ComponentFieldFlags Flags)
	{
		return addFieldOfType(calculateFieldByteOffset(FieldMember), ComponentFieldType::Colour, FieldName, DisplayName, Flags, 0.01f);
	}

	/**
	 * @brief Scene files read and write this component through its description (its Saved fields, in a block named
	 * after the component). Only for components whose saved data is entirely described fields.
	 * @return This builder.
	 */
	ComponentDescriptionBuilder& loadAndSaveThroughDescription()
	{
		m_Description.m_IsLoadedAndSavedByDescription = true;
		return *this;
	}

private:
	/**
	 * @brief How far into the component a member starts, measured on a real (default) component.
	 * @param FieldMember The member.
	 * @return Its offset in bytes.
	 */
	template <typename FieldValueType>
	[[nodiscard]] static std::size_t calculateFieldByteOffset(FieldValueType ComponentType::* FieldMember)
	{
		const ComponentType SampleComponent{};
		const auto* ComponentStart = reinterpret_cast<const std::byte*>(&SampleComponent);
		const auto* FieldStart = reinterpret_cast<const std::byte*>(&(SampleComponent.*FieldMember));
		return static_cast<std::size_t>(FieldStart - ComponentStart);
	}

	/**
	 * @brief Adds the field to the description.
	 * @return This builder.
	 */
	ComponentDescriptionBuilder& addFieldOfType(std::size_t ByteOffset, ComponentFieldType FieldType, std::string_view FieldName, std::string_view DisplayName,
		ComponentFieldFlags Flags, float EditStep)
	{
		m_Description.m_Fields.push_back(ComponentFieldDescription{ std::string(FieldName), std::string(DisplayName), FieldType, ByteOffset, Flags, EditStep });
		return *this;
	}

	ComponentDescription& m_Description;	///< Owned by the registry
};

/**
 * @brief Every described component, by name.
 *
 * Engine components are described once at startup (registerEngineComponentDescriptions). Later, scripts will add their
 * own components here the same way, and every tool using descriptions handles them with no extra code.
 */
class ComponentDescriptionRegistry
{
public:
	/**
	 * @brief Starts describing a component type. Chain addField calls on the result.
	 * @param ComponentName Its name in scene files and scripts ("freeFlyController"). Must be unique.
	 * @param DisplayName Its name in the inspector ("Free-fly controller").
	 * @return A builder for its fields.
	 */
	template <typename ComponentType>
	ComponentDescriptionBuilder<ComponentType> describeComponent(std::string_view ComponentName, std::string_view DisplayName)
	{
		static_assert(!std::is_empty_v<ComponentType>, "Tag components (no fields) can't be described yet.");

		auto NewDescription = std::make_unique<ComponentDescription>();
		NewDescription->m_ComponentName = ComponentName;
		NewDescription->m_DisplayName = DisplayName;
		NewDescription->m_ComponentSizeInBytes = sizeof(ComponentType);
		// A lambda without captures turns into a plain function pointer: the only place that knows the C++ type
		NewDescription->m_TryGetComponent = [](entt::registry& Registry, entt::entity Entity) -> void*
			{
				return Registry.try_get<ComponentType>(Entity);
			};
		NewDescription->m_TryGetConstComponent = [](const entt::registry& Registry, entt::entity Entity) -> const void*
			{
				return Registry.try_get<ComponentType>(Entity);
			};
		NewDescription->m_AddComponent = [](entt::registry& Registry, entt::entity Entity) -> void*
			{
				return &Registry.get_or_emplace<ComponentType>(Entity);
			};
		return ComponentDescriptionBuilder<ComponentType>(addDescription(std::move(NewDescription)));
	}

	/**
	 * @brief A component's description by name.
	 * @param ComponentName As given to describeComponent.
	 * @return The description, or nullptr if nothing has that name.
	 */
	[[nodiscard]] const ComponentDescription* findDescription(std::string_view ComponentName) const;

	/**
	 * @brief Every description, in the order they were added.
	 * @return The descriptions.
	 */
	[[nodiscard]] const std::vector<std::unique_ptr<ComponentDescription>>& getDescriptions() const noexcept { return m_Descriptions; }

private:
	/**
	 * @brief Takes ownership of a new description and indexes it by name (logs an error if the name is taken).
	 * @param NewDescription The description.
	 * @return It, now owned by the registry.
	 */
	ComponentDescription& addDescription(std::unique_ptr<ComponentDescription> NewDescription);

	/// unique_ptr so a description never moves in memory (builders and the name lookup point at it)
	std::vector<std::unique_ptr<ComponentDescription>> m_Descriptions;
	HashMap<std::string, ComponentDescription*> m_DescriptionsByComponentName;	///< Component name -> description
};

}

#endif // !HEPHAESTIAN_COMPONENTDESCRIPTION_H