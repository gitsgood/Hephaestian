/**
 * @file HephaestianSettingsWidget.cpp
 * @brief The settings window's sections, and redirecting edits to the scene where it overrides a setting.
 */
#include "Hephaestian/UI/HephaestianSettingsWidget.h"

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string>

#include <imgui.h>

#include <Vulkanised/utils/FileUtils.h>

#include "Hephaestian/Core/AssetPaths.h"
#include "Hephaestian/ECS/Systems/MovementSystems.h"
#include "Hephaestian/Input/KeyNames.h"

namespace Hephaestian::UI
{

namespace
{
	constexpr const char* c_SceneOverrideLabelSuffix{ " (scene is overriding this, changes will apply to the scene)." };	///< Added to a control's label while the scene overrides it
	constexpr float c_ControlWidthInPixels{ 260.0f };	///< Colour pickers and position drags

	constexpr float c_KeyBindingButtonOffsetInPixels{ 180.0f };	///< Where the key buttons start, so they line up
	constexpr float c_KeyBindingButtonWidthInPixels{ 200.0f };	///< Wide enough for "Press a key (Esc cancels)"

	/**
	 * @brief What a scene's load button says.
	 * @param SceneFilePath The scene file.
	 * @return Its name without ".json" and ".scene" ("Main.scene.json" -> "Main").
	 */
	[[nodiscard]] std::string makeSceneButtonLabel(const std::filesystem::path& SceneFilePath)
	{
		std::string SceneName = SceneFilePath.filename().string();
		for (const std::string_view ExtensionToStrip : { ".json", ".scene" })
		{
			if (SceneName.size() > ExtensionToStrip.size() && SceneName.ends_with(ExtensionToStrip))
			{
				SceneName.resize(SceneName.size() - ExtensionToStrip.size());
			}
		}
		return SceneName;
	}

	/**
	 * @brief Which ImGui control an environment setting is edited with.
	 */
	enum class EnvironmentControlKind
	{
		ColourPicker,	///< RGB colour, 0 to 1
		PositionDrag	///< x, y, z dragged with the mouse
	};
}

HephaestianSettingsWidget::HephaestianSettingsWidget(HephaestianSettingsManager& SettingsManagerToEdit, Scene& SceneToManage, Assets::AssetLibrary& AssetLibraryForSceneLoading,
	Vulkanised::VulkanRenderer& RendererToInspect, const InputManager& InputToListenTo, const PlayerInputCommandBuilder& LocalPlayerInputCommandBuilder)
	: m_SettingsManager(SettingsManagerToEdit)
	, m_Scene(SceneToManage)
	, m_AssetLibrary(AssetLibraryForSceneLoading)
	, m_Renderer(RendererToInspect)
	, m_Input(InputToListenTo)
	, m_LocalPlayerInputCommandBuilder(LocalPlayerInputCommandBuilder)
{
	// Every .json in assets/Scenes gets a load button. Looked up once, at startup. Debug builds list the repository's
	// folder (Core/AssetPaths.h), so clicking a scene reloads exactly the file being edited.
	const std::filesystem::path ScenesDirectory = getGameAssetsDirectory() / "Scenes";
	std::error_code DirectoryIterationError;
	for (const std::filesystem::directory_entry& CurrentDirectoryEntry : std::filesystem::directory_iterator(ScenesDirectory, DirectoryIterationError))
	{
		if (CurrentDirectoryEntry.is_regular_file() && CurrentDirectoryEntry.path().extension() == ".json")
		{
			m_SceneFilePaths.push_back(CurrentDirectoryEntry.path());
		}
	}
	std::ranges::sort(m_SceneFilePaths);
}

void HephaestianSettingsWidget::drawSettingsWindow()
{
	// Only the first time ever: after that, ImGui remembers where you left it (imgui.ini, next to the exe)
	ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_FirstUseEver);
	// The window fits its contents, so a long label (like the scene override note) is never cut off
	if (ImGui::Begin("Hephaestian Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
	{
		ImGui::PushItemWidth(c_ControlWidthInPixels);	// Fixed: auto-resizing and window-relative widths would feed each other
		drawSceneSection();
		drawEnvironmentSection();
		drawCameraSection();
		drawKeyBindingsSection();
		drawSimulationSection();
		drawAudioSection();
		drawRendererStatisticsSection();
		ImGui::PopItemWidth();
	}
	ImGui::End();

	// Nothing is being dragged/typed into any more (this also covers the colour picker popup): now it's worth saving
	if (m_HasUnsavedContinuousEdit && !ImGui::IsAnyItemActive())
	{
		m_SettingsManager.saveSettingsToFile();
		m_HasUnsavedContinuousEdit = false;
	}
}

void HephaestianSettingsWidget::drawSceneSection()
{
	ImGui::SeparatorText("Scenes");
	if (m_SceneFilePaths.empty())
	{
		ImGui::TextUnformatted("No scene files in assets/Scenes.");
	}

	// One button per scene file. Clicking the loaded one reloads it from disk (throwing away unsaved changes).
	const std::filesystem::path LoadedSceneFilePath = m_Scene.getLoadedSceneFilePath();	// A copy: loading below replaces it
	for (const std::filesystem::path& CurrentSceneFilePath : m_SceneFilePaths)
	{
		std::error_code EquivalenceCheckError;
		const bool IsCurrentSceneLoaded = !LoadedSceneFilePath.empty() && std::filesystem::equivalent(CurrentSceneFilePath, LoadedSceneFilePath, EquivalenceCheckError);
		const std::string ButtonLabel = makeSceneButtonLabel(CurrentSceneFilePath) + (IsCurrentSceneLoaded ? " (loaded)" : "") + "##" + CurrentSceneFilePath.string();
		if (ImGui::Button(ButtonLabel.c_str()))
		{
			m_Scene.loadFromJsonFile(CurrentSceneFilePath, m_AssetLibrary);
		}
		ImGui::SameLine();
	}
	ImGui::NewLine();

	// Saving is always a deliberate click: nothing writes to a scene file on its own
	ImGui::BeginDisabled(LoadedSceneFilePath.empty());
	if (ImGui::Button("Save scene"))
	{
		m_Scene.saveOverLoadedSceneFile();
	}
	ImGui::EndDisabled();
	if (!LoadedSceneFilePath.empty())
	{
		ImGui::SameLine();
		ImGui::TextDisabled("%s", LoadedSceneFilePath.filename().string().c_str());
	}
}

void HephaestianSettingsWidget::drawCameraSection()
{
	ImGui::SeparatorText("Camera");
	const HephaestianSettings& CurrentSettings = m_SettingsManager.getCurrentSettings();

	// Like the environment: edited in the scene while the scene overrides it (kept on disk by "Save scene")
	std::optional<std::string>& SceneControlSchemeOverride = m_Scene.getEnvironmentOverrides().m_CameraControlScheme;
	const bool IsSceneOverriding = SceneControlSchemeOverride.has_value();
	const std::string ControlSchemeLabel = std::string("Control scheme") + (IsSceneOverriding ? c_SceneOverrideLabelSuffix : "");
	const std::string& CurrentControlSchemeName = IsSceneOverriding ? SceneControlSchemeOverride.value() : CurrentSettings.m_CameraControlScheme;

	constexpr std::array<Systems::CameraControlScheme, 2> c_ControlSchemeChoices{ Systems::CameraControlScheme::WorldCoordinates, Systems::CameraControlScheme::Relative };
	constexpr std::array<const char*, 2> c_ControlSchemeChoiceLabels{ "World coordinates", "Relative" };
	const Systems::CameraControlScheme CurrentControlScheme = Systems::parseCameraControlSchemeName(CurrentControlSchemeName).value_or(Systems::CameraControlScheme::WorldCoordinates);
	int SelectedControlSchemeIndex = static_cast<int>(std::ranges::find(c_ControlSchemeChoices, CurrentControlScheme) - c_ControlSchemeChoices.begin());
	if (ImGui::Combo(ControlSchemeLabel.c_str(), &SelectedControlSchemeIndex, c_ControlSchemeChoiceLabels.data(), static_cast<int>(c_ControlSchemeChoiceLabels.size())))
	{
		const std::string SelectedControlSchemeName{ Systems::getCameraControlSchemeName(c_ControlSchemeChoices[static_cast<std::size_t>(SelectedControlSchemeIndex)]) };
		if (IsSceneOverriding)
		{
			SceneControlSchemeOverride = SelectedControlSchemeName;
		}
		else
		{
			m_SettingsManager.modifySettings([SelectedControlSchemeName](HephaestianSettings& Settings) { Settings.m_CameraControlScheme = SelectedControlSchemeName; });
		}
	}
	ImGui::SetItemTooltip("World coordinates: the mouse turns around the world's vertical axis and stops short of straight up or down.\n"
		"Relative: every turn is around the camera's own axes, with no limits, like a spaceship.");
}

void HephaestianSettingsWidget::drawSimulationSection()
{
	ImGui::SeparatorText("Simulation");
	const HephaestianSettings& CurrentSettings = m_SettingsManager.getCurrentSettings();

	// Shown clamped, so a bad value from the file appears as what's actually used
	int EditedTickRateInHertz = std::clamp(CurrentSettings.m_SimulationTickRateInHertz, c_MinimumSimulationTickRateInHertz, c_MaximumSimulationTickRateInHertz);
	if (ImGui::SliderInt("Tick rate", &EditedTickRateInHertz, c_MinimumSimulationTickRateInHertz, c_MaximumSimulationTickRateInHertz, "%d Hz", ImGuiSliderFlags_AlwaysClamp))
	{
		// Applied live while dragging, written to the file once released (see the end of drawSettingsWindow)
		m_SettingsManager.setAutomaticallySaveRuntimeChanges(false);
		m_SettingsManager.modifySettings([EditedTickRateInHertz](HephaestianSettings& Settings) { Settings.m_SimulationTickRateInHertz = EditedTickRateInHertz; });
		m_SettingsManager.setAutomaticallySaveRuntimeChanges(true);
		m_HasUnsavedContinuousEdit = true;
	}
	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("How many times per second the game logic runs. Rendering interpolates between ticks, so lower rates still look smooth, just a little delayed.");
	}
}

void HephaestianSettingsWidget::drawEnvironmentSection()
{
	ImGui::SeparatorText("Rendering");

	// Read fresh every frame, so a change from anywhere else (the JSON on disk, a scene load...) shows up here immediately
	const HephaestianSettings& CurrentSettings = m_SettingsManager.getCurrentSettings();
	SceneEnvironmentOverrides& SceneOverrides = m_Scene.getEnvironmentOverrides();

	// - Infinite grid: a click is a one-off edit, so it's saved straight away
	bool ShowInfiniteGrid = CurrentSettings.m_ShowInfiniteGrid;
	if (ImGui::Checkbox("Infinite grid", &ShowInfiniteGrid))
	{
		m_SettingsManager.modifySettings([ShowInfiniteGrid](HephaestianSettings& Settings) { Settings.m_ShowInfiniteGrid = ShowInfiniteGrid; });
	}
	ImGui::SameLine();
	bool IsVerticalSyncEnabled = CurrentSettings.m_IsVerticalSyncEnabled;
	if (ImGui::Checkbox("Vertical sync", &IsVerticalSyncEnabled))
	{
		m_SettingsManager.modifySettings([IsVerticalSyncEnabled](HephaestianSettings& Settings) { Settings.m_IsVerticalSyncEnabled = IsVerticalSyncEnabled; });
	}

	// Dragging a colour or a position changes it every frame: apply live, but hold off on writing the file until released
	auto applyContinuousSettingsEdit = [this](const std::function<void(HephaestianSettings&)>& EditToApply)
	{
		m_SettingsManager.setAutomaticallySaveRuntimeChanges(false);
		m_SettingsManager.modifySettings(EditToApply);
		m_SettingsManager.setAutomaticallySaveRuntimeChanges(true);
		m_HasUnsavedContinuousEdit = true;
	};

	// A value the scene overrides is edited IN THE SCENE (kept on disk only by "Save scene"); otherwise in the engine settings
	auto drawEnvironmentControl = [&](const char* BaseLabel, EnvironmentControlKind ControlKind, std::optional<std::array<float, 3>>& SceneOverrideValue,
		const std::array<float, 3>& EngineSettingValue, std::array<float, 3> HephaestianSettings::* EngineSettingMember)
	{
		const bool IsSceneOverriding = SceneOverrideValue.has_value();
		const std::string ControlLabel = std::string(BaseLabel) + (IsSceneOverriding ? c_SceneOverrideLabelSuffix : "");
		std::array<float, 3> EditedValue = IsSceneOverriding ? SceneOverrideValue.value() : EngineSettingValue;

		const bool WasValueChanged = ControlKind == EnvironmentControlKind::ColourPicker
			? ImGui::ColorEdit3(ControlLabel.c_str(), EditedValue.data())
			: ImGui::DragFloat3(ControlLabel.c_str(), EditedValue.data(), 1.0f, -5000.0f, 5000.0f, "%.1f");
		if (!WasValueChanged)
		{
			return;
		}

		if (IsSceneOverriding)
		{
			SceneOverrideValue = EditedValue;
		}
		else
		{
			applyContinuousSettingsEdit([&EditedValue, EngineSettingMember](HephaestianSettings& Settings) { Settings.*EngineSettingMember = EditedValue; });
		}
	};

	drawEnvironmentControl("Background colour", EnvironmentControlKind::ColourPicker, SceneOverrides.m_ClearColour, CurrentSettings.m_BackgroundClearColour, &HephaestianSettings::m_BackgroundClearColour);

	// Light: world position (drag a number, or double-click it to type one) and colour
	ImGui::SeparatorText("Light");
	drawEnvironmentControl("Light position", EnvironmentControlKind::PositionDrag, SceneOverrides.m_LightWorldPosition, CurrentSettings.m_LightWorldPosition, &HephaestianSettings::m_LightWorldPosition);
	drawEnvironmentControl("Light colour", EnvironmentControlKind::ColourPicker, SceneOverrides.m_LightColour, CurrentSettings.m_LightColour, &HephaestianSettings::m_LightColour);
}

void HephaestianSettingsWidget::drawAudioSection()
{
	ImGui::SeparatorText("Audio");
	const HephaestianSettings& CurrentSettings = m_SettingsManager.getCurrentSettings();

	// - Volume: like the environment, edited in the scene when the scene overrides it (kept on disk by "Save scene")
	std::optional<float>& SceneVolumeOverride = m_Scene.getEnvironmentOverrides().m_AudioVolume;
	const bool IsSceneOverriding = SceneVolumeOverride.has_value();
	const std::string VolumeLabel = std::string("Volume") + (IsSceneOverriding ? c_SceneOverrideLabelSuffix : "");
	float EditedVolumeInPercent = (IsSceneOverriding ? SceneVolumeOverride.value() : CurrentSettings.m_AudioVolume) * 100.0f;
	if (ImGui::SliderFloat(VolumeLabel.c_str(), &EditedVolumeInPercent, 0.0f, 100.0f, "%.0f%%"))
	{
		const float EditedVolume = std::clamp(EditedVolumeInPercent / 100.0f, 0.0f, 1.0f);
		if (IsSceneOverriding)
		{
			SceneVolumeOverride = EditedVolume;
		}
		else
		{
			// Applied live while dragging, written to the file once released
			m_SettingsManager.setAutomaticallySaveRuntimeChanges(false);
			m_SettingsManager.modifySettings([EditedVolume](HephaestianSettings& Settings) { Settings.m_AudioVolume = EditedVolume; });
			m_SettingsManager.setAutomaticallySaveRuntimeChanges(true);
			m_HasUnsavedContinuousEdit = true;
		}
	}

	// - Mute, and muting while the window is in the background: the player's own choices, always engine settings
	bool IsAudioMuted = CurrentSettings.m_IsAudioMuted;
	if (ImGui::Checkbox("Mute", &IsAudioMuted))
	{
		m_SettingsManager.modifySettings([IsAudioMuted](HephaestianSettings& Settings) { Settings.m_IsAudioMuted = IsAudioMuted; });
	}
	ImGui::SameLine();
	bool ShouldMuteAudioWhenUnfocused = CurrentSettings.m_ShouldMuteAudioWhenUnfocused;
	if (ImGui::Checkbox("Mute when unfocused or minimised", &ShouldMuteAudioWhenUnfocused))
	{
		m_SettingsManager.modifySettings([ShouldMuteAudioWhenUnfocused](HephaestianSettings& Settings) { Settings.m_ShouldMuteAudioWhenUnfocused = ShouldMuteAudioWhenUnfocused; });
	}

	// - HRTF: also the player's (it's about their headphones), switched live
	constexpr std::array<Audio::HrtfMode, 3> c_HrtfModeChoices{ Audio::HrtfMode::Automatic, Audio::HrtfMode::On, Audio::HrtfMode::Off };
	constexpr std::array<const char*, 3> c_HrtfModeChoiceLabels{ "Auto (on when Windows reports headphones)", "On", "Off" };
	const Audio::HrtfMode CurrentHrtfMode = Audio::parseHrtfModeName(CurrentSettings.m_AudioHrtfMode).value_or(Audio::HrtfMode::Automatic);
	int SelectedHrtfModeIndex = static_cast<int>(std::ranges::find(c_HrtfModeChoices, CurrentHrtfMode) - c_HrtfModeChoices.begin());
	if (ImGui::Combo("HRTF (3D for headphones)", &SelectedHrtfModeIndex, c_HrtfModeChoiceLabels.data(), static_cast<int>(c_HrtfModeChoiceLabels.size())))
	{
		const std::string SelectedHrtfModeName{ Audio::getHrtfModeName(c_HrtfModeChoices[static_cast<std::size_t>(SelectedHrtfModeIndex)]) };
		m_SettingsManager.modifySettings([SelectedHrtfModeName](HephaestianSettings& Settings) { Settings.m_AudioHrtfMode = SelectedHrtfModeName; });
	}
	ImGui::SetItemTooltip("Makes sounds come from above, below and behind through headphones (wrong on speakers).\n"
		"Some sound cards switch to headphones themselves while Windows still reports speakers: pick On for those.\n"
		"Turn off the card's own virtual surround (e.g. SBX Surround) while it's on, or the sound is processed twice.");

	// - What it's playing through
	if (const Audio::AudioEngine* AudioEngine = m_Scene.getAudioEngine(); AudioEngine != nullptr)
	{
		const Audio::AudioStatistics Statistics = AudioEngine->getStatistics();
		if (!Statistics.m_IsDeviceOpen)
		{
			ImGui::TextDisabled("No audio device: running silent");
			return;
		}
		ImGui::TextDisabled("%s", Statistics.m_DeviceName.c_str());
		const std::string HrtfStatusLine = "HRTF: " + Statistics.m_HrtfStatusDescription + (Statistics.m_HrtfName.empty() ? "" : " (" + Statistics.m_HrtfName + ")");
		ImGui::TextDisabled("%s", HrtfStatusLine.c_str());
		ImGui::TextDisabled("Voices: %u / %u (%u streaming)   Underruns: %llu   Cut short: %llu", Statistics.m_VoicesInUse, Statistics.m_VoiceCapacity,
			Statistics.m_StreamingVoices, static_cast<unsigned long long>(Statistics.m_StreamUnderrunCount), static_cast<unsigned long long>(Statistics.m_StolenVoiceCount));
	}
}

void HephaestianSettingsWidget::drawRendererStatisticsSection()
{
	if (!ImGui::CollapsingHeader("Renderer statistics"))
	{
		return;
	}

	const Vulkanised::Rendering::FrameStatistics& Statistics = m_Renderer.getFrameStatistics();
	const std::string GpuName{ m_Renderer.getGpuName() };
	ImGui::TextDisabled("%s", GpuName.c_str());

	const float FramesPerSecond = Statistics.m_FrameIntervalInMilliseconds > 0.0f ? 1000.0f / Statistics.m_FrameIntervalInMilliseconds : 0.0f;
	ImGui::Text("Frame: %.2f ms (%.0f FPS)", Statistics.m_FrameIntervalInMilliseconds, FramesPerSecond);
	ImGui::Text("CPU submit: %.3f ms   CPU waiting on GPU: %.3f ms", Statistics.m_CpuSubmitTimeInMilliseconds, Statistics.m_CpuWaitForGpuTimeInMilliseconds);
	if (Statistics.m_IsGpuTimingAvailable)
	{
		ImGui::Text("GPU frame: %.3f ms", Statistics.m_GpuFrameTimeInMilliseconds);
	}
	else
	{
		ImGui::TextDisabled("GPU frame: not measurable on this GPU");
	}

	ImGui::Text("Instances: %u submitted, %u culled, %u drawn", Statistics.m_SubmittedInstanceCount, Statistics.m_CulledInstanceCount, Statistics.m_DrawnInstanceCount);
	ImGui::Text("Indirect draws: %u (one per visible mesh, all in one call)", Statistics.m_DrawCallCount);

	// Debug toggles, not saved: culling on/off, and freezing it (fly out and see what the frozen camera keeps)
	bool IsFrustumCullingEnabled = m_Renderer.isFrustumCullingEnabled();
	if (ImGui::Checkbox("Frustum culling", &IsFrustumCullingEnabled))
	{
		m_Renderer.setFrustumCullingEnabled(IsFrustumCullingEnabled);
	}
	ImGui::SameLine();
	bool IsFrustumCullingFrozen = m_Renderer.isFrustumCullingFrozen();
	if (ImGui::Checkbox("Freeze culling", &IsFrustumCullingFrozen))
	{
		m_Renderer.setFrustumCullingFrozen(IsFrustumCullingFrozen);
	}

	constexpr double c_BytesPerMegabyte{ 1024.0 * 1024.0 };
	const Vulkanised::Rendering::GpuMemoryStatistics MemoryStatistics = m_Renderer.getGpuMemoryStatistics();
	ImGui::Text("GPU memory: %.1f MB used, %.1f MB reserved, %.0f MB budget", MemoryStatistics.m_UsedBytes / c_BytesPerMegabyte,
		MemoryStatistics.m_ReservedBytes / c_BytesPerMegabyte, MemoryStatistics.m_DeviceLocalBudgetBytes / c_BytesPerMegabyte);
	ImGui::Text("Allocations: %u resources in %u memory blocks", MemoryStatistics.m_AllocationCount, MemoryStatistics.m_DeviceMemoryBlockCount);
	ImGui::Text("Textures: %u loaded", m_Renderer.getLiveTextureCount());
}

void HephaestianSettingsWidget::drawKeyBindingsSection()
{
	if (!ImGui::CollapsingHeader("Key bindings"))
	{
		m_ActionWaitingForKey.reset();	// Collapsing the section cancels a rebind in progress
		return;
	}

	const std::vector<InputActionDefinition>& InputActions = m_LocalPlayerInputCommandBuilder.getInputActionTable().getActions();

	// 1. WAITING FOR A KEY: the first nameable key pressed this frame becomes the binding. Escape cancels; F12 stays the
	//    screenshot key (main.cpp), so it can't be taken.
	if (m_ActionWaitingForKey.has_value())
	{
		if (m_Input.wasKeyPressedThisFrame(GLFW_KEY_ESCAPE))
		{
			m_ActionWaitingForKey.reset();
		}
		else
		{
			for (int GlfwKeyCode = 0; GlfwKeyCode <= GLFW_KEY_LAST; ++GlfwKeyCode)
			{
				if (GlfwKeyCode == GLFW_KEY_F12 || !m_Input.wasKeyPressedThisFrame(GlfwKeyCode))
				{
					continue;
				}
				const std::string KeyName = getKeyName(GlfwKeyCode);
				if (KeyName.empty())
				{
					continue;	// A key with no name couldn't be saved: keep waiting for another
				}

				// Copied into the lambda: the settings manager may run it later (if it's busy notifying subscribers)
				const std::string ActionName = InputActions[m_ActionWaitingForKey.value()].m_ActionName;
				m_SettingsManager.modifySettings([ActionName, KeyName](HephaestianSettings& Settings) { Settings.m_KeyBindingsByActionName[ActionName] = KeyName; });
				m_ActionWaitingForKey.reset();
				break;
			}
		}
	}

	// 2. ONE ROW PER ACTION: its name, its key (click to change), a warning if another action has the same key, and a
	//    reset when the player changed it
	const HephaestianSettings& CurrentSettings = m_SettingsManager.getCurrentSettings();
	for (std::size_t ActionIndex = 0; ActionIndex < InputActions.size(); ++ActionIndex)
	{
		const InputActionDefinition& Action = InputActions[ActionIndex];
		const InputActionIndex CurrentActionIndex = static_cast<InputActionIndex>(ActionIndex);
		const int BoundGlfwKeyCode = m_LocalPlayerInputCommandBuilder.getKeyForAction(CurrentActionIndex);
		const bool IsBound = BoundGlfwKeyCode != GLFW_KEY_UNKNOWN;

		ImGui::PushID(static_cast<int>(ActionIndex));	// Every row has buttons with the same labels: ImGui needs them told apart

		ImGui::AlignTextToFramePadding();
		ImGui::TextUnformatted(Action.m_DisplayName.c_str());
		ImGui::SameLine(c_KeyBindingButtonOffsetInPixels);

		const bool IsWaitingForThisAction = m_ActionWaitingForKey == CurrentActionIndex;
		const std::string KeyButtonLabel = IsWaitingForThisAction ? std::string("Press a key (Esc cancels)") : (IsBound ? getKeyName(BoundGlfwKeyCode) : std::string("(unbound)"));
		if (ImGui::Button(KeyButtonLabel.c_str(), ImVec2(c_KeyBindingButtonWidthInPixels, 0.0f)))
		{
			m_ActionWaitingForKey = CurrentActionIndex;
		}

		// The same key on two actions makes both trigger together: allowed, but worth pointing out (two unbound ones aren't a clash)
		for (std::size_t OtherActionIndex = 0; IsBound && OtherActionIndex < InputActions.size(); ++OtherActionIndex)
		{
			if (OtherActionIndex != ActionIndex && m_LocalPlayerInputCommandBuilder.getKeyForAction(static_cast<InputActionIndex>(OtherActionIndex)) == BoundGlfwKeyCode)
			{
				ImGui::SameLine();
				ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "(!)");
				if (ImGui::IsItemHovered())
				{
					ImGui::SetTooltip("Also bound to %s", InputActions[OtherActionIndex].m_DisplayName.c_str());
				}
				break;
			}
		}

		if (CurrentSettings.m_KeyBindingsByActionName.contains(Action.m_ActionName))
		{
			ImGui::SameLine();
			if (ImGui::SmallButton("Reset"))
			{
				m_SettingsManager.modifySettings([ActionName = Action.m_ActionName](HephaestianSettings& Settings) { Settings.m_KeyBindingsByActionName.erase(ActionName); });
			}
		}

		ImGui::PopID();
	}

	if (!CurrentSettings.m_KeyBindingsByActionName.empty() && ImGui::Button("Reset all to defaults"))
	{
		m_SettingsManager.modifySettings([](HephaestianSettings& Settings) { Settings.m_KeyBindingsByActionName.clear(); });
	}
}

}
