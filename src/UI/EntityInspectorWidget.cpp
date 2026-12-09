/**
 * @file EntityInspectorWidget.cpp
 * @brief The entity list, and drawing any described field.
 */
#include "Hephaestian/UI/EntityInspectorWidget.h"

#include <array>
#include <cstdint>
#include <format>
#include <string>

#include <imgui.h>

#include "Hephaestian/ECS/Components.h"

namespace Hephaestian::UI
{

namespace
{
	constexpr float c_WindowWidthInPixels{ 420.0f };		///< On first launch (ImGui remembers it afterwards)
	constexpr float c_WindowHeightInPixels{ 560.0f };		///< On first launch
	constexpr float c_EntityListHeightInPixels{ 180.0f };	///< The list scrolls, so the components below stay in view
	constexpr std::size_t c_TextFieldBufferSize{ 256 };		///< Longest text editable in one go
}

EntityInspectorWidget::EntityInspectorWidget(Scene& SceneToInspect, const ComponentDescriptionRegistry& ComponentDescriptionsToUse)
	: m_Scene(SceneToInspect), m_ComponentDescriptions(ComponentDescriptionsToUse)
{
}

void EntityInspectorWidget::drawInspectorWindow()
{
	ImGui::SetNextWindowSize(ImVec2(c_WindowWidthInPixels, c_WindowHeightInPixels), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Entity inspector"))
	{
		ImGui::End();	// Collapsed: End is still needed
		return;
	}

	drawEntityList();
	ImGui::Separator();

	// Looked up every frame: gone (destroyed, or another scene loaded) means nothing is shown, never a wrong entity
	const entt::entity SelectedEntity = m_Scene.findEntityByStableIdentifier(m_SelectedStableIdentifier);
	if (SelectedEntity == entt::null)
	{
		ImGui::TextDisabled("Select an entity above.");
	}
	else
	{
		drawSelectedEntity(SelectedEntity);
	}

	ImGui::End();
}

void EntityInspectorWidget::drawEntityList()
{
	if (ImGui::BeginChild("EntityList", ImVec2(0.0f, c_EntityListHeightInPixels), ImGuiChildFlags_Borders))
	{
		entt::registry& Registry = m_Scene.getRegistry();
		for (auto [CurrentEntity, Name, StableIdentifierRecord] : Registry.view<Components::NameComponent, Components::StableIdentifierComponent>().each())
		{
			// "##" hides the rest from the label but keeps it in the ImGui ID: two entities may share a name, never a uid
			const std::string ItemLabel = std::format("{}##{}", Name.m_EntityName, formatStableEntityIdentifier(StableIdentifierRecord.m_Identifier));
			if (ImGui::Selectable(ItemLabel.c_str(), StableIdentifierRecord.m_Identifier == m_SelectedStableIdentifier))
			{
				m_SelectedStableIdentifier = StableIdentifierRecord.m_Identifier;
			}
		}
	}
	ImGui::EndChild();	// Always, whatever BeginChild returned
}

void EntityInspectorWidget::drawSelectedEntity(entt::entity SelectedEntity)
{
	entt::registry& Registry = m_Scene.getRegistry();

	ImGui::Text("uid %s", formatStableEntityIdentifier(m_SelectedStableIdentifier).c_str());
	ImGui::SameLine();
	ImGui::TextDisabled("(entt::entity %u this run)", static_cast<unsigned int>(entt::to_integral(SelectedEntity)));

	for (const std::unique_ptr<ComponentDescription>& Description : m_ComponentDescriptions.getDescriptions())
	{
		void* ComponentData = Description->m_TryGetComponent(Registry, SelectedEntity);
		if (ComponentData == nullptr)
		{
			continue;	// The entity doesn't have this one
		}

		ImGui::PushID(Description->m_ComponentName.c_str());	// Two components may both have a "Visible" field
		if (ImGui::CollapsingHeader(Description->m_DisplayName.c_str(), ImGuiTreeNodeFlags_DefaultOpen))
		{
			for (const ComponentFieldDescription& Field : Description->m_Fields)
			{
				drawFieldControl(Field, ComponentData);
			}
		}
		ImGui::PopID();
	}
}

void EntityInspectorWidget::drawFieldControl(const ComponentFieldDescription& Field, void* ComponentData)
{
	const char* const FieldLabel = Field.m_DisplayName.c_str();

	ImGui::BeginDisabled(!hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Editable));
	switch (Field.m_FieldType)
	{
	case ComponentFieldType::Boolean:
		ImGui::Checkbox(FieldLabel, &accessComponentField<bool>(ComponentData, Field));
		break;
	case ComponentFieldType::UnsignedInteger:
		ImGui::DragScalar(FieldLabel, ImGuiDataType_U32, &accessComponentField<std::uint32_t>(ComponentData, Field), Field.m_EditStep);
		break;
	case ComponentFieldType::Float:
		ImGui::DragFloat(FieldLabel, &accessComponentField<float>(ComponentData, Field), Field.m_EditStep, 0.0f, 0.0f, "%.4f");
		break;
	case ComponentFieldType::Vector2:
		ImGui::DragFloat2(FieldLabel, &accessComponentField<glm::vec2>(ComponentData, Field).x, Field.m_EditStep, 0.0f, 0.0f, "%.3f");
		break;
	case ComponentFieldType::Vector3:
		ImGui::DragFloat3(FieldLabel, &accessComponentField<glm::vec3>(ComponentData, Field).x, Field.m_EditStep, 0.0f, 0.0f, "%.3f");
		break;
	case ComponentFieldType::Colour:
		ImGui::ColorEdit3(FieldLabel, &accessComponentField<glm::vec3>(ComponentData, Field).x);
		break;
	case ComponentFieldType::Text:
	{
		// ImGui edits a char buffer: copy in, and copy back only when it changed. Live edit off: the change applies on
		// Enter, Tab or clicking away, not on every key (a script path half typed would be looked up, a name sent over the network...)
		std::string& FieldText = accessComponentField<std::string>(ComponentData, Field);
		std::array<char, c_TextFieldBufferSize> TextBuffer{};
		FieldText.copy(TextBuffer.data(), TextBuffer.size() - 1);
		ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputText, false);
		const bool WasTextApplied = ImGui::InputText(FieldLabel, TextBuffer.data(), TextBuffer.size());
		ImGui::PopItemFlag();
		if (WasTextApplied)
		{
			FieldText = TextBuffer.data();
		}
		break;
	}
	}
	ImGui::EndDisabled();

	// What the description says about it, on hover (works on disabled controls too)
	std::string TooltipText = std::format("\"{}\"", Field.m_FieldName);
	if (hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Saved)) { TooltipText += ", saved"; }
	if (hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Replicated)) { TooltipText += ", replicated"; }
	if (!hasComponentFieldFlag(Field.m_Flags, ComponentFieldFlags::Editable)) { TooltipText += ", read-only"; }
	ImGui::SetItemTooltip("%s", TooltipText.c_str());
}

}